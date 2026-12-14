// Process memory queries for the benchmark report (apps/spellstrike only):
// app_sysmem_posix.cpp (Linux /proc/self/status VmHWM, macOS getrusage) and
// app_sysmem_win32.cpp (GetProcessMemoryInfo PeakWorkingSetSize).
#pragma once

#include "engine/core/types.h"

namespace app {

// Peak resident set size of this process in bytes (0 if unknown).
grim::usize sysmem_peak_resident_bytes();

}  // namespace app
