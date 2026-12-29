// Windows implementation of engine/core/crash.h.
#include "engine/core/crash.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// dbghelp.h must follow windows.h.
#include <dbghelp.h>

#include <csignal>
#include <cstdio>

#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace grim {

namespace {

constexpr USHORT kMaxFrames = 62;  // the limit of CaptureStackBackTrace on old systems

bool write_minidump(const char* path, EXCEPTION_POINTERS* exception) {
    wchar_t wide[2048];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 2048) <= 0) return false;
    HANDLE file = CreateFileW(wide, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    MINIDUMP_EXCEPTION_INFORMATION info;
    info.ThreadId = GetCurrentThreadId();
    info.ExceptionPointers = exception;
    info.ClientPointers = FALSE;
    const BOOL written = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpWithDataSegs,
                                           exception ? &info : nullptr, nullptr, nullptr);
    CloseHandle(file);
    return written != FALSE;
}

void write_frames(FILE* out, unsigned long code, const char* dump_path) {
    std::fprintf(out, "CRASH: exception %08lx, call stack:\n", code);
    void* frames[kMaxFrames];
    const USHORT count = CaptureStackBackTrace(0, kMaxFrames, frames, nullptr);
    for (USHORT i = 0; i < count; ++i) {
        HMODULE module = nullptr;
        char name[MAX_PATH] = "?";
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<const char*>(frames[i]), &module);
        if (module) GetModuleFileNameA(module, name, sizeof(name));
        const unsigned long long offset = static_cast<unsigned long long>(static_cast<const char*>(frames[i]) -
                                                                          reinterpret_cast<const char*>(module));
        std::fprintf(out, "%s(+0x%llx)\n", name, offset);
    }
    if (dump_path[0]) std::fprintf(out, "minidump: %s\n", dump_path);
    std::fflush(out);
}

void report(EXCEPTION_POINTERS* exception, unsigned long code) {
    const char* log_path = detail::log_file_path();
    char dump_path[1040];
    if (log_path[0]) {
        str_format(dump_path, sizeof(dump_path), "%s.dmp", log_path);
    } else {
        str_copy(dump_path, sizeof(dump_path), "crash.dmp");
    }
    if (!write_minidump(dump_path, exception)) dump_path[0] = '\0';
    write_frames(stderr, code, dump_path);
    if (FILE* log = detail::log_file_after_crash()) write_frames(log, code, dump_path);
}

LONG WINAPI on_exception(EXCEPTION_POINTERS* exception) {
    report(exception, exception && exception->ExceptionRecord ? exception->ExceptionRecord->ExceptionCode : 0);
    return EXCEPTION_CONTINUE_SEARCH;  // Windows ends the process as it would have
}

// abort() raises no exception.
void on_abort(int) { report(nullptr, 0); }

}  // namespace

bool crash_handler_install() {
    SetUnhandledExceptionFilter(on_exception);
    std::signal(SIGABRT, on_abort);
    return true;
}

}  // namespace grim
