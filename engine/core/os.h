// Thin operating-system shims used by core (implemented in os_posix.cpp and os_win32.cpp). Higher-level platform
// services (windows, input, user paths) live in engine/platform; these are the few OS calls the foundation needs.
#pragma once

#include <cstdio>
#include <ctime>

#include "engine/core/types.h"

namespace grim {

// process_resident_bytes() is implemented in os_*.cpp too; its public
// declaration is in engine/core/memory.h (one declaration: -Wredundant-decls).

// True when a debugger is attached (best effort; false if unknown).
bool os_debugger_present();

// std::fopen for a UTF-8 path. Windows reads the path of std::fopen in the code page of the user, so a name with an
// umlaut would not be found.
FILE* os_fopen(const char* path, const char* mode);

// Renames `from` to `to`, atomically replacing `to` when it exists (UTF-8 paths).
bool os_rename_replace(const char* from, const char* to);

// 64 bits from the operating system's cryptographic random generator: what nobody outside the process can guess (a
// match seed). Not for simulation code. False when the system has none to give.
bool os_random_u64(u64* out);

namespace detail {

// True when `stream` is an interactive terminal.
bool os_stream_is_terminal(FILE* stream);

// Prepares the console for ANSI escape sequences (Windows 10+ virtual
// terminal processing). Returns false if colours cannot be shown.
bool os_enable_terminal_colors(FILE* stream);

// Sends a line to the platform debugger output (OutputDebugString on
// Windows; no-op elsewhere).
void os_debug_output(const char* text);

// Suspends the thread; it may wake a little late, or early after a signal.
void os_sleep(f64 seconds);

// Thread-safe local time (localtime_r / localtime_s; std::localtime returns a
// shared static buffer). Returns false if the conversion fails.
bool os_local_time(std::time_t t, std::tm* out);

}  // namespace detail
}  // namespace grim
