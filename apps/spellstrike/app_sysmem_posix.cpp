// Peak resident set size on POSIX systems (see app_sysmem.h).
#include "apps/spellstrike/app_sysmem.h"

#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>

namespace app {

grim::usize sysmem_peak_resident_bytes() {
#if defined(__linux__)
    // VmHWM ("high water mark") in /proc/self/status, in kB.
    const int fd = ::open("/proc/self/status", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        char buffer[4096];
        const ssize_t n = ::read(fd, buffer, sizeof(buffer) - 1);
        ::close(fd);
        if (n > 0) {
            buffer[n] = '\0';
            if (const char* line = std::strstr(buffer, "VmHWM:")) {
                const unsigned long long kb = std::strtoull(line + 6, nullptr, 10);
                if (kb > 0) return static_cast<grim::usize>(kb) * 1024u;
            }
        }
    }
#endif
    struct rusage usage;
    std::memset(&usage, 0, sizeof(usage));
    if (::getrusage(RUSAGE_SELF, &usage) == 0 && usage.ru_maxrss > 0) {
#if defined(__APPLE__)
        return static_cast<grim::usize>(usage.ru_maxrss);  // bytes on macOS
#else
        return static_cast<grim::usize>(usage.ru_maxrss) * 1024u;  // kB elsewhere
#endif
    }
    return 0;
}

}  // namespace app
