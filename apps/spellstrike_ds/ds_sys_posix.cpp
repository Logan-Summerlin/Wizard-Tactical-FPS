// Dedicated server platform services, POSIX (see ds_sys.h).
#include <poll.h>
#include <signal.h>  // NOLINT(modernize-deprecated-headers): sigaction is POSIX, <csignal> does not declare it
#include <unistd.h>

#include <cstdlib>
#include <cstring>

#ifdef __GLIBC__
#include <malloc.h>
#endif

#include "apps/spellstrike_ds/ds_sys.h"
#include "engine/core/string_util.h"

namespace ds {

namespace {

constexpr usize kInputBytes = 8192;
char g_input[kInputBytes];
usize g_input_len = 0;
bool g_stdin_open = true;
volatile sig_atomic_t g_quit = 0;

void on_signal(int) { g_quit = 1; }

// Reading the terminal from a background job (`spellstrike_ds &`) would stop the whole process. -1: not a terminal, or
// not the one that controls this process.
bool may_read_stdin() {
    const pid_t foreground = tcgetpgrp(STDIN_FILENO);
    return foreground == -1 || foreground == getpgrp();
}

}  // namespace

void init_memory() {
#ifdef __GLIBC__
    // By default glibc raises this threshold to the size of each large block that is freed. After the first map the files
    // of all later ones would lie in the heap, which hardly ever shrinks: 33 MB after six maps instead of 13.
    // NOLINTNEXTLINE(concurrency-mt-unsafe): main calls this first, before there is a second thread
    mallopt(M_MMAP_THRESHOLD, 256 * 1024);
#endif
}

void console_init() { g_stdin_open = true; }

bool console_read_line(char* line, usize cap) {
    // Pull whatever is available without blocking.
    while (g_stdin_open && g_input_len < kInputBytes && may_read_stdin()) {
        pollfd pfd;
        pfd.fd = STDIN_FILENO;
        pfd.events = POLLIN;
        pfd.revents = 0;
        if (poll(&pfd, 1, 0) <= 0 || !(pfd.revents & (POLLIN | POLLHUP))) break;
        const ssize_t n = read(STDIN_FILENO, g_input + g_input_len, kInputBytes - g_input_len);
        if (n <= 0) {
            g_stdin_open = false;  // EOF or error: no more console input (the server keeps running)
            break;
        }
        g_input_len += static_cast<usize>(n);
    }
    for (usize i = 0; i < g_input_len; ++i) {
        if (g_input[i] != '\n') continue;
        usize len = i;
        if (len > 0 && g_input[len - 1] == '\r') --len;
        grim::str_copy(line, cap, std::string_view(g_input, len));
        std::memmove(g_input, g_input + i + 1, g_input_len - i - 1);
        g_input_len -= i + 1;
        return true;
    }
    if (g_input_len == kInputBytes) g_input_len = 0;  // a line longer than the buffer: drop it
    if (!g_stdin_open && g_input_len > 0) {
        // Last line without a newline.
        grim::str_copy(line, cap, std::string_view(g_input, g_input_len));
        g_input_len = 0;
        return true;
    }
    return false;
}

bool user_dir(const char* name, char* out, usize cap) {
    char lower[64] = {};
    grim::str_copy(lower, sizeof(lower), name ? name : "");
    for (char* c = lower; *c; ++c) {
        if (*c >= 'A' && *c <= 'Z') *c = static_cast<char>(*c - 'A' + 'a');
    }
    if (!lower[0]) return false;
    const char* xdg = std::getenv("XDG_DATA_HOME");
    if (xdg && xdg[0] == '/') {
        grim::str_format(out, cap, "%s/%s", xdg, lower);
        return true;
    }
    const char* home = std::getenv("HOME");
    if (!home || !home[0]) return false;
    grim::str_format(out, cap, "%s/.local/share/%s", home, lower);
    return true;
}

void install_quit_handler() {
    struct sigaction sa;
    std::memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);
}

bool quit_requested() { return g_quit != 0; }

void quit_complete() {}

}  // namespace ds
