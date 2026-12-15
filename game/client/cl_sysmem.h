// Process memory queries for the benchmark report (game client benchmarks):
// cl_sysmem_posix.cpp (Linux /proc/self/status VmHWM, macOS getrusage) and
// cl_sysmem_win32.cpp (GetProcessMemoryInfo PeakWorkingSetSize).
#pragma once

#include "engine/core/types.h"

namespace game {

// Peak resident set size of this process in bytes (0 if unknown).
grim::usize sysmem_peak_resident_bytes();

}  // namespace game
