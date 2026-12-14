// Thin operating-system shims used by core (implemented in os_posix.cpp and
// os_win32.cpp). Higher-level platform services (windows, input, user paths)
// live in engine/platform; these are the few OS calls the foundation needs.
#pragma once

#include <cstdio>

#include "engine/core/types.h"

namespace grim {

// Resident set size of this process in bytes (best effort; 0 if unknown).
usize process_resident_bytes();

// True when a debugger is attached (best effort; false if unknown).
bool os_debugger_present();

namespace detail {

// True when `stream` is an interactive terminal.
bool os_stream_is_terminal(FILE* stream);

// Prepares the console for ANSI escape sequences (Windows 10+ virtual
// terminal processing). Returns false if colours cannot be shown.
bool os_enable_terminal_colors(FILE* stream);

// Sends a line to the platform debugger output (OutputDebugString on
// Windows; no-op elsewhere).
void os_debug_output(const char* text);

}  // namespace detail
}  // namespace grim
