// Windows implementation of engine/core/os.h.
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

bool os_local_time(std::time_t t, std::tm* out) { return out && localtime_s(out, &t) == 0; }

}  // namespace detail
}  // namespace grim
