// POSIX implementation of the engine/fs OS layer (Linux, macOS).
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstring>

#include <dirent.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#include "engine/core/string_util.h"
#include "engine/fs/fs_os.h"

namespace grim::fs_os {
namespace {

bool path_ok(const char* path) { return path && path[0] != '\0' && std::strlen(path) < kMaxRealPath; }

i64 mtime_of(const struct ::stat& st) {
#if defined(__APPLE__)
    return static_cast<i64>(st.st_mtimespec.tv_sec) * 1000000000ll + st.st_mtimespec.tv_nsec;
#else
    return static_cast<i64>(st.st_mtim.tv_sec) * 1000000000ll + st.st_mtim.tv_nsec;
#endif
}

int to_fd(File f) { return static_cast<int>(f.handle); }

}  // namespace

bool stat(const char* path, FileStat* out) {
    if (!path_ok(path)) return false;
    struct ::stat st {};
    if (::stat(path, &st) != 0) return false;
    if (out) {
        out->size = S_ISREG(st.st_mode) ? static_cast<u64>(st.st_size) : 0;
        out->mtime_ns = mtime_of(st);
        out->is_file = S_ISREG(st.st_mode);
        out->is_dir = S_ISDIR(st.st_mode);
    }
    return true;
}

bool list_dir(const char* path, ListDirFn fn, void* user) {
    if (!path_ok(path) || !fn) return false;
    DIR* dir = ::opendir(path);
    if (!dir) return false;
    char full[kMaxRealPath];
    while (struct dirent* e = ::readdir(dir)) {
        const char* name = e->d_name;
        if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'))) continue;
        bool is_dir = false;
        bool need_stat = true;
#if defined(DT_DIR)
        if (e->d_type == DT_DIR) {
            is_dir = true;
            need_stat = false;
        } else if (e->d_type == DT_REG) {
            need_stat = false;
        }
#endif
        if (need_stat) {
            // Unknown type or a symbolic link: ask stat (follows links).
            str_format(full, sizeof(full), "%s/%s", path, name);
            struct ::stat st {};
            is_dir = ::stat(full, &st) == 0 && S_ISDIR(st.st_mode);
        }
        if (!fn(name, is_dir, user)) break;
    }
    ::closedir(dir);
    return true;
}

bool make_dir(const char* path) {
    if (!path_ok(path)) return false;
    if (::mkdir(path, 0755) == 0) return true;
    if (errno != EEXIST) return false;
    struct ::stat st {};
    return ::stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

bool rename_replace(const char* from, const char* to) {
    if (!path_ok(from) || !path_ok(to)) return false;
    return ::rename(from, to) == 0;
}

bool remove_file(const char* path) {
    if (!path_ok(path)) return false;
    return ::unlink(path) == 0;
}

bool open_read(const char* path, File* out, u64* size) {
    if (!out) return false;
    out->handle = -1;
    if (!path_ok(path)) return false;
    int fd;
    do {
        fd = ::open(path, O_RDONLY | O_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0) return false;
    struct ::stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(fd);
        return false;
    }
    out->handle = fd;
    if (size) *size = static_cast<u64>(st.st_size);
    return true;
}

bool read_exact(File file, void* dst, usize size) {
    if (!file.valid()) return false;
    u8* p = static_cast<u8*>(dst);
    while (size > 0) {
        const usize chunk = size > (1u << 30) ? (1u << 30) : size;
        const ssize_t n = ::read(to_fd(file), p, chunk);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;  // unexpected end of file
        p += n;
        size -= static_cast<usize>(n);
    }
    return true;
}

bool open_write(const char* path, File* out) {
    if (!out) return false;
    out->handle = -1;
    if (!path_ok(path)) return false;
    int fd;
    do {
        fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0) return false;
    out->handle = fd;
    return true;
}

bool write_all(File file, const void* data, usize size) {
    if (!file.valid()) return false;
    const u8* p = static_cast<const u8*>(data);
    while (size > 0) {
        const usize chunk = size > (1u << 30) ? (1u << 30) : size;
        const ssize_t n = ::write(to_fd(file), p, chunk);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        p += n;
        size -= static_cast<usize>(n);
    }
    return true;
}

bool sync(File file) {
    if (!file.valid()) return false;
#if defined(__APPLE__)
    return ::fsync(to_fd(file)) == 0;
#else
    return ::fdatasync(to_fd(file)) == 0;
#endif
}

void close(File* file) {
    if (!file || !file->valid()) return;
    ::close(to_fd(*file));
    file->handle = -1;
}

bool map_file(const char* path, Mapping* out) {
    if (!out) return false;
    *out = Mapping{};
    File f;
    u64 size = 0;
    if (!open_read(path, &f, &size)) return false;
    if (size == 0 || size > static_cast<u64>(SIZE_MAX)) {
        close(&f);
        return false;
    }
    void* p = ::mmap(nullptr, static_cast<usize>(size), PROT_READ, MAP_PRIVATE, to_fd(f), 0);
    close(&f);  // the mapping keeps the file referenced
    if (p == MAP_FAILED) return false;
    out->data = static_cast<const u8*>(p);
    out->size = size;
    return true;
}

void unmap_file(Mapping* mapping) {
    if (!mapping || !mapping->data) return;
    ::munmap(const_cast<u8*>(mapping->data), static_cast<usize>(mapping->size));
    *mapping = Mapping{};
}

bool executable_path(char* out, usize cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
#if defined(__APPLE__)
    char buffer[kMaxRealPath];
    uint32_t size = sizeof(buffer);
    if (_NSGetExecutablePath(buffer, &size) != 0) return false;
    char resolved[PATH_MAX];
    const char* src = ::realpath(buffer, resolved) ? resolved : buffer;
    if (std::strlen(src) >= cap) return false;
    str_copy(out, cap, src);
    return true;
#else
    char buffer[kMaxRealPath];
    const ssize_t n = ::readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (n <= 0 || static_cast<usize>(n) >= cap) return false;
    buffer[n] = '\0';
    str_copy(out, cap, buffer);
    return true;
#endif
}

u32 process_id() { return static_cast<u32>(::getpid()); }

}  // namespace grim::fs_os
