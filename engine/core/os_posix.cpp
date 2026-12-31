// POSIX (Linux, macOS) implementation of engine/core/os.h.
#include "engine/core/os.h"

#include <fcntl.h>
#include <sys/random.h>
#include <sys/resource.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>

#include "engine/core/memory.h"  // process_resident_bytes()

namespace grim {

usize process_resident_bytes() {
#if GRIM_PLATFORM_LINUX
    // /proc/self/statm: "size resident shared text lib data dt" in pages.
    int fd = ::open("/proc/self/statm", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        char buffer[128];
        ssize_t n = ::read(fd, buffer, sizeof(buffer) - 1);
        ::close(fd);
        if (n > 0) {
            buffer[n] = '\0';
            char* cursor = buffer;
            std::strtoull(cursor, &cursor, 10);  // total program size (skipped)
            unsigned long long resident_pages = std::strtoull(cursor, nullptr, 10);
            long page_size = ::sysconf(_SC_PAGESIZE);
            if (page_size > 0) {
                return static_cast<usize>(resident_pages) * static_cast<usize>(page_size);
            }
        }
    }
#endif
    // Fallback: peak resident size (KiB on Linux, bytes on macOS).
    struct rusage usage;
    if (::getrusage(RUSAGE_SELF, &usage) == 0) {
#if GRIM_PLATFORM_MACOS
        return static_cast<usize>(usage.ru_maxrss);
#else
        return static_cast<usize>(usage.ru_maxrss) * 1024u;
#endif
    }
    return 0;
}

bool os_debugger_present() {
#if GRIM_PLATFORM_LINUX
    int fd = ::open("/proc/self/status", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    char buffer[2048];
    ssize_t n = ::read(fd, buffer, sizeof(buffer) - 1);
    ::close(fd);
    if (n <= 0) return false;
    buffer[n] = '\0';
    const char* tracer = std::strstr(buffer, "TracerPid:");
    if (!tracer) return false;
    tracer += 10;
    while (*tracer == ' ' || *tracer == '\t') ++tracer;
    return *tracer != '0' && *tracer != '\0';
#else
    return false;
#endif
}

FILE* os_fopen(const char* path, const char* mode) { return std::fopen(path, mode); }

bool os_rename_replace(const char* from, const char* to) { return std::rename(from, to) == 0; }

bool os_random_u64(u64* out) { return ::getentropy(out, sizeof(*out)) == 0; }

namespace detail {

bool os_stream_is_terminal(FILE* stream) { return stream && ::isatty(::fileno(stream)) != 0; }

bool os_enable_terminal_colors(FILE* stream) {
    if (!os_stream_is_terminal(stream)) return false;
    const char* term = std::getenv("TERM");
    return !(term && std::strcmp(term, "dumb") == 0);
}

void os_debug_output(const char* text) { GRIM_UNUSED(text); }

void os_sleep(f64 seconds) {
    timespec t;
    t.tv_sec = static_cast<time_t>(seconds);
    t.tv_nsec = static_cast<long>((seconds - static_cast<f64>(t.tv_sec)) * 1e9);
    ::nanosleep(&t, nullptr);
}

bool os_local_time(std::time_t t, std::tm* out) { return out && ::localtime_r(&t, out) != nullptr; }

}  // namespace detail
}  // namespace grim
