// Peak resident set size on Windows (see cl_sysmem.h).
#include "game/client/cl_sysmem.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// psapi.h must follow windows.h. K32GetProcessMemoryInfo lives in kernel32
// (Windows 7+), so no psapi.lib link dependency is needed.
#include <psapi.h>

namespace game {

grim::usize sysmem_peak_resident_bytes() {
    PROCESS_MEMORY_COUNTERS counters;
    ZeroMemory(&counters, sizeof(counters));
    counters.cb = sizeof(counters);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) {
        return static_cast<grim::usize>(counters.PeakWorkingSetSize);
    }
    return 0;
}

}  // namespace game
