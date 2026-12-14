// Assertion reporting (see types.h).
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

#include "engine/core/log.h"
#include "engine/core/os.h"
#include "engine/core/types.h"

namespace grim {
namespace {

std::atomic<AssertHandler> g_assert_handler{nullptr};
thread_local bool t_in_assert = false;

void default_assert_handler(const char* file, int line, const char* expression, const char* message) {
    GRIM_UNUSED(file);
    GRIM_UNUSED(line);
    GRIM_UNUSED(expression);
    GRIM_UNUSED(message);
    log_flush();
    if (os_debugger_present()) {
        GRIM_DEBUG_BREAK();
    }
    std::abort();
}

void report(const char* file, int line, const char* expression, const char* message) {
    // A failing assertion inside the logger (or the handler) must not recurse.
    if (!t_in_assert) {
        t_in_assert = true;
        if (message[0] != '\0') {
            log_write(LogLevel::Error, "Assertion failed: %s (%s) at %s:%d", expression, message, file, line);
        } else {
            log_write(LogLevel::Error, "Assertion failed: %s at %s:%d", expression, file, line);
        }
        t_in_assert = false;
    } else {
        std::fprintf(stderr, "Assertion failed (nested): %s at %s:%d\n", expression, file, line);
    }
    AssertHandler handler = g_assert_handler.load(std::memory_order_acquire);
    (handler ? handler : default_assert_handler)(file, line, expression, message);
}

}  // namespace

AssertHandler set_assert_handler(AssertHandler handler) {
    return g_assert_handler.exchange(handler, std::memory_order_acq_rel);
}

namespace detail {

void assert_failed(const char* file, int line, const char* expression) { report(file, line, expression, ""); }

void assert_failed_fmt(const char* file, int line, const char* expression, const char* fmt, ...) {
    char message[512];
    va_list args;
    va_start(args, fmt);
    const int n = std::vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);
    if (n < 0) message[0] = '\0';
    report(file, line, expression, message);
}

bool verify_failed(const char* file, int line, const char* expression) {
    report(file, line, expression, "");
    return false;
}

void unreachable_reached(const char* file, int line) {
    report(file, line, "GRIM_UNREACHABLE()", "unreachable code reached");
    log_flush();
    std::abort();
}

}  // namespace detail
}  // namespace grim
