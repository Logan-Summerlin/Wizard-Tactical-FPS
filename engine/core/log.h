// Logging.
//
// Style: free functions grim::log_trace / log_debug / log_info / log_warn /
// log_error / log_fatal taking a printf format. log_fatal() flushes every sink
// and aborts the process; every other level returns.
//
//   grim::log_info("loaded %s (%u faces)", name, count);
//
// Messages are formatted into a 4 KiB stack buffer (longer messages are
// truncated and end in "..."), then handed to every registered sink while the
// log mutex is held, so logging is safe from any thread and never allocates.
// A single trailing newline is stripped; embedded newlines are passed through
// (the console buffer splits them into separate lines).
//
// Filtering: messages below the minimum level (default Info) are dropped,
// except that Debug messages pass when the `developer` cvar is >= 1 and Trace
// messages pass when it is >= 2.
//
// Sinks:
//   * the built-in standard stream sink (Info and below -> stdout, Warn and
//     above -> stderr, ANSI colours when attached to a terminal); toggle with
//     log_set_stdout_enabled() / log_set_colors();
//   * an optional file sink opened with log_open_file();
//   * user sinks added with log_add_sink() (e.g. grim::ConsoleBuffer).
// Sinks must not log themselves; a re-entrant call from a sink is written to
// stderr directly instead of recursing.
#pragma once

#include <cstdarg>

#include "engine/core/types.h"

namespace grim {

enum class LogLevel : u8 { Trace, Debug, Info, Warn, Error, Fatal };

using LogSinkFn = void (*)(LogLevel level, const char* line, void* user);

inline constexpr usize kLogMaxMessage = 4096;

void log_write(LogLevel level, const char* fmt, ...) GRIM_PRINTF_FMT(2, 3);
void log_writev(LogLevel level, const char* fmt, va_list args) GRIM_PRINTF_FMT(2, 0);

void log_trace(const char* fmt, ...) GRIM_PRINTF_FMT(1, 2);
void log_debug(const char* fmt, ...) GRIM_PRINTF_FMT(1, 2);
void log_info(const char* fmt, ...) GRIM_PRINTF_FMT(1, 2);
void log_warn(const char* fmt, ...) GRIM_PRINTF_FMT(1, 2);
void log_error(const char* fmt, ...) GRIM_PRINTF_FMT(1, 2);
[[noreturn]] void log_fatal(const char* fmt, ...) GRIM_PRINTF_FMT(1, 2);

// True when a message at `level` would currently be emitted. Use it to skip
// expensive argument preparation.
bool log_enabled(LogLevel level);

void log_set_min_level(LogLevel level);
LogLevel log_min_level();

// Registers a sink (max 16). Returns false if the table is full or the same
// (fn, user) pair is already registered.
bool log_add_sink(LogSinkFn fn, void* user);
void log_remove_sink(LogSinkFn fn, void* user);

void log_set_stdout_enabled(bool enabled);
// Colours default to on when stdout is a terminal.
void log_set_colors(bool enabled);

// Opens (truncates) a log file; every line is written with a timestamp and
// level tag. Returns false if the file cannot be opened. Replaces any
// previously opened file.
bool log_open_file(const char* path);
void log_close_file();
void log_flush();

const char* log_level_name(LogLevel level);  // "trace", "debug", "info", ...

}  // namespace grim
