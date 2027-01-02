// Dedicated server platform services, Windows (see ds_sys.h). Console input: a reader thread blocks in ReadFile on the
// standard input handle (console or pipe) and hands complete lines to the main thread through a small locked ring, so
// the tick loop never blocks.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstring>

#include "apps/spellstrike_ds/ds_sys.h"
#include "engine/core/string_util.h"

namespace ds {

namespace {

constexpr usize kLineBytes = 1024;
constexpr usize kLines = 32;

CRITICAL_SECTION g_lock;
bool g_lock_ready = false;
char g_lines[kLines][kLineBytes];
usize g_head = 0;
usize g_count = 0;
HANDLE g_thread = nullptr;
volatile LONG g_quit = 0;
HANDLE g_done = nullptr;  // signalled by quit_complete

void push_line(const char* text, usize len) {
    if (len >= kLineBytes) len = kLineBytes - 1;
    EnterCriticalSection(&g_lock);
    if (g_count < kLines) {
        char* dst = g_lines[(g_head + g_count) % kLines];
        std::memcpy(dst, text, len);
        dst[len] = '\0';
        ++g_count;
    }
    LeaveCriticalSection(&g_lock);
}

DWORD WINAPI reader_thread(LPVOID) {
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    if (in == nullptr || in == INVALID_HANDLE_VALUE) return 0;
    char pending[kLineBytes];
    usize len = 0;
    for (;;) {
        char buf[256];
        DWORD got = 0;
        if (!ReadFile(in, buf, sizeof(buf), &got, nullptr) || got == 0) break;
        for (DWORD i = 0; i < got; ++i) {
            const char c = buf[i];
            if (c == '\r') continue;
            if (c == '\n') {
                push_line(pending, len);
                len = 0;
            } else if (len + 1 < kLineBytes) {
                pending[len++] = c;
            }
        }
    }
    if (len > 0) push_line(pending, len);
    return 0;
}

// Runs on a thread of its own. For a closed console, a log-off and a shutdown, Windows ends the process when this
// returns, at the latest after five seconds.
BOOL WINAPI on_console_event(DWORD event) {
    InterlockedExchange(&g_quit, 1);
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT && g_done) WaitForSingleObject(g_done, 5000);
    return TRUE;
}

}  // namespace

void init_memory() {}  // the Windows heap gives large blocks back

void console_init() {
    if (!g_lock_ready) {
        InitializeCriticalSection(&g_lock);
        g_lock_ready = true;
    }
    // Never joined: it may be blocked in ReadFile, and ends with the process.
    if (!g_thread) g_thread = CreateThread(nullptr, 0, reader_thread, nullptr, 0, nullptr);
}

bool console_read_line(char* line, usize cap) {
    if (!g_lock_ready) return false;
    bool got = false;
    EnterCriticalSection(&g_lock);
    if (g_count > 0) {
        grim::str_copy(line, cap, g_lines[g_head]);
        g_head = (g_head + 1) % kLines;
        --g_count;
        got = true;
    }
    LeaveCriticalSection(&g_lock);
    return got;
}

bool user_dir(const char* name, char* out, usize cap) {
    if (!name || !name[0]) return false;
    wchar_t wide[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"APPDATA", wide, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return false;
    char utf8[MAX_PATH * 3];
    const int len =
        WideCharToMultiByte(CP_UTF8, 0, wide, static_cast<int>(n), utf8, sizeof(utf8) - 1, nullptr, nullptr);
    if (len <= 0) return false;
    utf8[len] = '\0';
    for (int i = 0; i < len; ++i) {
        if (utf8[i] == '\\') utf8[i] = '/';
    }
    grim::str_format(out, cap, "%s/%s", utf8, name);
    return true;
}

void install_quit_handler() {
    g_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    SetConsoleCtrlHandler(on_console_event, TRUE);
}

bool quit_requested() { return InterlockedCompareExchange(&g_quit, 0, 0) != 0; }

void quit_complete() {
    if (g_done) SetEvent(g_done);
}

}  // namespace ds
