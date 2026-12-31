// Windows implementation of engine/core/os.h.
#define _CRT_RAND_S  // rand_s(), before the first C header
#include "engine/core/os.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// psapi.h must follow windows.h. K32GetProcessMemoryInfo lives in kernel32
// (Windows 7+), so no psapi.lib link dependency is needed.
#include <psapi.h>

#include <io.h>
#include <share.h>

#include <cstdlib>

#include "engine/core/memory.h"  // process_resident_bytes()

namespace grim {

usize process_resident_bytes() {
    PROCESS_MEMORY_COUNTERS counters;
    ZeroMemory(&counters, sizeof(counters));
    counters.cb = sizeof(counters);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) {
        return static_cast<usize>(counters.WorkingSetSize);
    }
    return 0;
}

namespace {

constexpr int kMaxWidePath = 2048;

bool widen(const char* utf8, wchar_t* out, int cap) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, out, cap) > 0;
}

}  // namespace

FILE* os_fopen(const char* path, const char* mode) {
    wchar_t wide_path[kMaxWidePath];
    wchar_t wide_mode[16];
    if (!widen(path, wide_path, kMaxWidePath) || !widen(mode, wide_mode, 16)) return nullptr;
    // Shared, unlike _wfopen_s: a running server's log can be read and its demo copied.
    return _wfsopen(wide_path, wide_mode, _SH_DENYNO);
}

bool os_rename_replace(const char* from, const char* to) {
    wchar_t wide_from[kMaxWidePath];
    wchar_t wide_to[kMaxWidePath];
    return widen(from, wide_from, kMaxWidePath) && widen(to, wide_to, kMaxWidePath) &&
           MoveFileExW(wide_from, wide_to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

bool os_random_u64(u64* out) {
    // rand_s draws from the system's generator (RtlGenRandom) and needs no import library.
    unsigned int high = 0;
    unsigned int low = 0;
    if (rand_s(&high) != 0 || rand_s(&low) != 0) return false;
    *out = (static_cast<u64>(high) << 32) | low;
    return true;
}

bool os_debugger_present() { return IsDebuggerPresent() != FALSE; }

namespace detail {

bool os_stream_is_terminal(FILE* stream) { return stream && _isatty(_fileno(stream)) != 0; }

bool os_enable_terminal_colors(FILE* stream) {
    if (!os_stream_is_terminal(stream)) return false;
    HANDLE handle = (stream == stderr) ? GetStdHandle(STD_ERROR_HANDLE) : GetStdHandle(STD_OUTPUT_HANDLE);
    if (handle == INVALID_HANDLE_VALUE || handle == nullptr) return false;
    DWORD mode = 0;
    if (!GetConsoleMode(handle, &mode)) return false;
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
    if (mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING) return true;
    return SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != FALSE;
}

void os_debug_output(const char* text) {
    if (IsDebuggerPresent()) {
        OutputDebugStringA(text);
        OutputDebugStringA("\n");
    }
}

void os_sleep(f64 seconds) {
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
    // Sleep() wakes at the system's 15.6 ms steps, longer than a server tick. High-resolution timers exist from Windows 10
    // version 1803 on.
    thread_local HANDLE t_timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                                         TIMER_MODIFY_STATE | SYNCHRONIZE);
    LARGE_INTEGER due;
    due.QuadPart = -static_cast<LONGLONG>(seconds * 1e7);  // relative, in steps of 100 ns
    if (t_timer && SetWaitableTimer(t_timer, &due, 0, nullptr, nullptr, FALSE)) {
        WaitForSingleObject(t_timer, INFINITE);
    } else {
        Sleep(static_cast<DWORD>(seconds * 1000.0));
    }
}

bool os_local_time(std::time_t t, std::tm* out) { return out && localtime_s(out, &t) == 0; }

}  // namespace detail
}  // namespace grim
