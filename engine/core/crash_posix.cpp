// POSIX implementation of engine/core/crash.h.
#include <execinfo.h>
#include <signal.h>  // NOLINT(modernize-deprecated-headers): sigaction is POSIX, <csignal> does not declare it
#include <unistd.h>

#include <cstring>

#include "engine/core/crash.h"
#include "engine/core/log.h"

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define GRIM_SANITIZER_BUILD 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define GRIM_SANITIZER_BUILD 1
#endif
#endif
#ifndef GRIM_SANITIZER_BUILD
#define GRIM_SANITIZER_BUILD 0
#endif

namespace grim {

namespace {

constexpr int kMaxFrames = 64;
constexpr int kSignals[] = {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL};
// A stack overflow leaves no room on the thread's own stack. SIGSTKSZ is not a constant in newer C libraries.
alignas(16) char g_signal_stack[64 * 1024];

const char* signal_text(int signal) {
    switch (signal) {
        case SIGSEGV: return "segmentation fault";
        case SIGABRT: return "abort";
        case SIGBUS: return "bus error";
        case SIGFPE: return "arithmetic error";
        case SIGILL: return "illegal instruction";
        default: return "signal";
    }
}

void write_text(int fd, const char* text) {
    // Nothing can be done about a failed write here.
    [[maybe_unused]] const ssize_t n = ::write(fd, text, std::strlen(text));
}

void write_report(int fd, int signal, void* const* frames, int count) {
    write_text(fd, "CRASH: ");
    write_text(fd, signal_text(signal));
    write_text(fd, ", call stack:\n");
    ::backtrace_symbols_fd(frames, count, fd);
}

// Only calls that are safe in a signal handler, except the flush of the log: that one takes no lock another thread holds.
void on_crash(int signal) {
    void* frames[kMaxFrames];
    const int count = ::backtrace(frames, kMaxFrames);
    write_report(STDERR_FILENO, signal, frames, count);
    if (FILE* log = detail::log_file_after_crash()) write_report(::fileno(log), signal, frames, count);
    // SA_RESETHAND restored the default action: the signal ends the process now.
    ::raise(signal);
}

}  // namespace

bool crash_handler_install() {
    if (GRIM_SANITIZER_BUILD) return false;
    // The first call loads a library, which a crashed process must not do.
    void* warm_up[1];
    ::backtrace(warm_up, 1);
    stack_t stack{};
    stack.ss_sp = g_signal_stack;
    stack.ss_size = sizeof(g_signal_stack);
    ::sigaltstack(&stack, nullptr);
    struct sigaction action {};
    action.sa_handler = on_crash;
    action.sa_flags = static_cast<int>(SA_ONSTACK | SA_RESETHAND);
    sigemptyset(&action.sa_mask);
    for (const int signal : kSignals) ::sigaction(signal, &action, nullptr);
    return true;
}

}  // namespace grim
