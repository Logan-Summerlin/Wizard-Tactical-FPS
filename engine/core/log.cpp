// Logging implementation (see log.h).
#include "engine/core/log.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <new>

#include "engine/core/cvar.h"
#include "engine/core/os.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"

namespace grim {

Cvar developer("developer", "0", CVAR_NONE,
               "Developer mode: 1 = debug output and developer cvars, 2 = also trace output", 0.0f, 2.0f);

namespace {

constexpr int kMaxSinks = 16;

struct Sink {
    LogSinkFn fn;
    void* user;
};

struct LogState {
    std::mutex mutex;
    Sink sinks[kMaxSinks] = {};
    int sink_count = 0;
    FILE* file = nullptr;
    char path[1024] = {};  // of `file`
    int colors = -1;       // -1 = not decided yet (auto-detect on first use)
};

// Constructed on first use (so logging works from any static initialiser) and intentionally never destroyed (so it also
// works from any static destructor). The C runtime flushes and closes the log file at exit.
LogState& state() {
    alignas(LogState) static unsigned char storage[sizeof(LogState)];
    static LogState* s = new (storage) LogState();
    return *s;
}

std::atomic<int> g_min_level{static_cast<int>(LogLevel::Info)};
std::atomic<bool> g_stdout_enabled{true};
thread_local bool t_in_log = false;

const char* level_tag(LogLevel level) {
    switch (level) {
        case LogLevel::Trace: return "trace: ";
        case LogLevel::Debug: return "debug: ";
        case LogLevel::Info: return "";
        case LogLevel::Warn: return "WARNING: ";
        case LogLevel::Error: return "ERROR: ";
        case LogLevel::Fatal: return "FATAL: ";
    }
    return "";
}

const char* level_color(LogLevel level) {
    switch (level) {
        case LogLevel::Trace:
        case LogLevel::Debug: return "\x1b[90m";  // grey
        case LogLevel::Info: return "";
        case LogLevel::Warn: return "\x1b[33m";   // yellow
        case LogLevel::Error: return "\x1b[31m";  // red
        case LogLevel::Fatal: return "\x1b[1;31m";
    }
    return "";
}

// Called with the mutex held.
void write_std_stream(LogState& s, LogLevel level, const char* line) {
    FILE* stream = level >= LogLevel::Warn ? stderr : stdout;
    if (s.colors < 0) {
        s.colors = (detail::os_enable_terminal_colors(stdout) && detail::os_enable_terminal_colors(stderr)) ? 1 : 0;
    }
    const char* color = s.colors ? level_color(level) : "";
    if (color[0]) {
        std::fprintf(stream, "%s%s%s\x1b[0m\n", color, level_tag(level), line);
    } else {
        std::fprintf(stream, "%s%s\n", level_tag(level), line);
    }
    if (level >= LogLevel::Error) std::fflush(stdout);
}

void write_file(LogState& s, LogLevel level, const char* line) {
    static const char kLevelChar[] = {'T', 'D', 'I', 'W', 'E', 'F'};
    std::fprintf(s.file, "[%10.3f] %c: %s\n", time_seconds(), kLevelChar[static_cast<int>(level)], line);
    if (level >= LogLevel::Warn) std::fflush(s.file);
}

void dispatch(LogLevel level, const char* line) {
    if (t_in_log) {
        // A sink logged: write directly instead of recursing (or deadlocking).
        std::fprintf(stderr, "%s%s\n", level_tag(level), line);
        return;
    }
    t_in_log = true;
    LogState& s = state();
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        if (g_stdout_enabled.load(std::memory_order_relaxed)) write_std_stream(s, level, line);
        if (s.file) write_file(s, level, line);
        detail::os_debug_output(line);
        for (int i = 0; i < s.sink_count; ++i) s.sinks[i].fn(level, line, s.sinks[i].user);
    }
    t_in_log = false;
}

}  // namespace

bool log_enabled(LogLevel level) {
    if (static_cast<int>(level) >= g_min_level.load(std::memory_order_relaxed)) return true;
    // Debug/trace output can also be switched on by the developer cvar.
    const i32 dev = developer.i();
    return (level == LogLevel::Debug && dev >= 1) || (level == LogLevel::Trace && dev >= 2);
}

void log_writev(LogLevel level, const char* fmt, va_list args) {
    if (!log_enabled(level)) return;
    char buffer[kLogMaxMessage];
    const int n = std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    usize length;
    if (n < 0) {
        std::strcpy(buffer, "<log format error>");
        length = std::strlen(buffer);
    } else if (static_cast<usize>(n) >= sizeof(buffer)) {
        length = sizeof(buffer) - 1;
        std::memcpy(buffer + length - 3, "...", 3);  // mark truncation
    } else {
        length = static_cast<usize>(n);
    }
    if (length > 0 && buffer[length - 1] == '\n') buffer[--length] = '\0';
    if (length > 0 && buffer[length - 1] == '\r') buffer[--length] = '\0';
    dispatch(level, buffer);
}

void log_write(LogLevel level, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    log_writev(level, fmt, args);
    va_end(args);
}

#define GRIM_LOG_FN(fn_name, level)      \
    void fn_name(const char* fmt, ...) { \
        va_list args;                    \
        va_start(args, fmt);             \
        log_writev(level, fmt, args);    \
        va_end(args);                    \
    }

GRIM_LOG_FN(log_trace, LogLevel::Trace)
GRIM_LOG_FN(log_debug, LogLevel::Debug)
GRIM_LOG_FN(log_info, LogLevel::Info)
GRIM_LOG_FN(log_warn, LogLevel::Warn)
GRIM_LOG_FN(log_error, LogLevel::Error)

#undef GRIM_LOG_FN

void log_fatal(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    log_writev(LogLevel::Fatal, fmt, args);
    va_end(args);
    log_flush();
    if (os_debugger_present()) {
        GRIM_DEBUG_BREAK();
    }
    std::abort();
}

void log_set_min_level(LogLevel level) { g_min_level.store(static_cast<int>(level), std::memory_order_relaxed); }

bool log_add_sink(LogSinkFn fn, void* user) {
    if (!fn) return false;
    LogState& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    for (int i = 0; i < s.sink_count; ++i) {
        if (s.sinks[i].fn == fn && s.sinks[i].user == user) return false;
    }
    if (s.sink_count >= kMaxSinks) return false;
    s.sinks[s.sink_count++] = Sink{fn, user};
    return true;
}

void log_remove_sink(LogSinkFn fn, void* user) {
    LogState& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    for (int i = 0; i < s.sink_count; ++i) {
        if (s.sinks[i].fn == fn && s.sinks[i].user == user) {
            for (int j = i; j + 1 < s.sink_count; ++j) s.sinks[j] = s.sinks[j + 1];
            --s.sink_count;
            return;
        }
    }
}

void log_set_stdout_enabled(bool enabled) { g_stdout_enabled.store(enabled, std::memory_order_relaxed); }

void log_set_colors(bool enabled) {
    LogState& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.colors = enabled ? (detail::os_enable_terminal_colors(stdout) ? 1 : 0) : 0;
}

bool log_open_file(const char* path) {
    {
        LogState& s = state();
        std::lock_guard<std::mutex> lock(s.mutex);
        if (s.file) std::fclose(s.file);
        s.file = nullptr;
        char previous[sizeof(s.path) + 8];
        str_format(previous, sizeof(previous), "%s.prev", path);
        os_rename_replace(path, previous);  // fails without a log of an earlier run: nothing to keep
        FILE* file = os_fopen(path, "w");
        if (!file) return false;
        s.file = file;
        str_copy(s.path, sizeof(s.path), path);
        char date[64] = "unknown date";
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        if (detail::os_local_time(now, &local)) std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", &local);
        std::fprintf(file, "Grimoire log opened %s\n", date);
        std::fflush(file);
    }
    return true;
}

void log_close_file() {
    LogState& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.file) {
        std::fclose(s.file);
        s.file = nullptr;
    }
}

void log_flush() {
    LogState& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    std::fflush(stdout);
    std::fflush(stderr);
    if (s.file) std::fflush(s.file);
}

namespace detail {

FILE* log_file_after_crash() {
    LogState& s = state();
    // Whoever holds the lock may be the crashed thread itself: never wait for it.
    if (!s.mutex.try_lock()) return s.file;
    if (s.file) std::fflush(s.file);
    s.mutex.unlock();
    return s.file;
}

const char* log_file_path() { return state().path; }

}  // namespace detail

}  // namespace grim
