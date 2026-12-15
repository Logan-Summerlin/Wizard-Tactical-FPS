// Error helpers (see result.h).
#include "engine/core/result.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace grim {

const char* error_code_name(ErrorCode code) {
    switch (code) {
        case ErrorCode::None: return "none";
        case ErrorCode::NotFound: return "not found";
        case ErrorCode::Io: return "i/o error";
        case ErrorCode::Corrupt: return "corrupt data";
        case ErrorCode::Unsupported: return "unsupported";
        case ErrorCode::OutOfMemory: return "out of memory";
        case ErrorCode::InvalidArgument: return "invalid argument";
        case ErrorCode::LimitExceeded: return "limit exceeded";
        case ErrorCode::Network: return "network error";
        case ErrorCode::Timeout: return "timeout";
        case ErrorCode::Internal: return "internal error";
    }
    return "unknown";
}

Error make_error(ErrorCode code, const char* fmt, ...) {
    Error error;
    // An error must never read as success.
    error.code = code == ErrorCode::None ? ErrorCode::Internal : code;
    va_list args;
    va_start(args, fmt);
    const int n = std::vsnprintf(error.message, sizeof(error.message), fmt, args);
    va_end(args);
    if (n < 0) error.message[0] = '\0';
    return error;
}

Error error_with_context(const Error& error, const char* prefix) {
    Error out;
    out.code = error.code == ErrorCode::None ? ErrorCode::Internal : error.code;
    // Built piecewise: truncation of long messages is intended.
    usize n = 0;
    auto put = [&](const char* text) {
        while (*text && n + 1 < sizeof(out.message)) out.message[n++] = *text++;
    };
    put(prefix ? prefix : "");
    put(": ");
    put(error.message);
    out.message[n] = '\0';
    return out;
}

}  // namespace grim
