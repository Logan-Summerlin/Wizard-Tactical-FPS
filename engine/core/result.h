// Error handling without exceptions.
//
//   Result<T>  holds either a T or an Error.
//   Status     = Result<void>: success or an Error.
//
//   grim::Result<Texture> load_texture(const char* path) {
//       if (!exists) return grim::make_error(grim::ErrorCode::NotFound, "no texture '%s'", path);
//       return texture;                       // implicit success
//   }
//   grim::Status save() {
//       GRIM_TRY(write_header());             // propagates the Error
//       return {};                            // success (or Status::success())
//   }
//   auto r = load_texture("x");
//   if (!r) grim::log_warn("%s", r.error().message);
//   Texture& t = r.value();
//
// value() on an error (and error() on a success) asserts.
#pragma once

#include <new>
#include <type_traits>
#include <utility>

#include "engine/core/types.h"

namespace grim {

enum class ErrorCode : u8 {
    None,
    NotFound,
    Io,
    Corrupt,
    Unsupported,
    OutOfMemory,
    InvalidArgument,
    LimitExceeded,
    Network,
    Timeout,
    Internal,
};

const char* error_code_name(ErrorCode code);  // "not found", "corrupt", ...

struct Error {
    ErrorCode code = ErrorCode::None;
    char message[160] = {};
};

// Builds an Error with a printf-style message (truncated to 159 chars).
Error make_error(ErrorCode code, const char* fmt, ...) GRIM_PRINTF_FMT(2, 3);
// Prepends "prefix: " to an existing message.
Error error_with_context(const Error& error, const char* prefix);

template <typename T>
class [[nodiscard]] Result {
    static_assert(!std::is_reference_v<T>, "Result<T&> is not supported; use a pointer");

public:
    // NOLINTBEGIN(google-explicit-constructor,hicpp-explicit-conversions): implicit by design, so
    // "return value;" builds a success and "return make_error(...);" a failure.
    Result(const T& value) : ok_(true) { new (&storage_.value) T(value); }
    Result(T&& value) : ok_(true) { new (&storage_.value) T(std::move(value)); }
    Result(const Error& error) : ok_(false) { new (&storage_.error) Error(error); }
    // NOLINTEND(google-explicit-constructor,hicpp-explicit-conversions)

    Result(const Result& other) : ok_(other.ok_) {
        if (ok_) {
            new (&storage_.value) T(other.storage_.value);
        } else {
            new (&storage_.error) Error(other.storage_.error);
        }
    }
    Result(Result&& other) noexcept : ok_(other.ok_) {
        if (ok_) {
            new (&storage_.value) T(std::move(other.storage_.value));
        } else {
            new (&storage_.error) Error(other.storage_.error);
        }
    }
    Result& operator=(const Result& other) {
        if (this != &other) {
            destroy();
            ok_ = other.ok_;
            if (ok_) {
                new (&storage_.value) T(other.storage_.value);
            } else {
                new (&storage_.error) Error(other.storage_.error);
            }
        }
        return *this;
    }
    Result& operator=(Result&& other) noexcept {
        if (this != &other) {
            destroy();
            ok_ = other.ok_;
            if (ok_) {
                new (&storage_.value) T(std::move(other.storage_.value));
            } else {
                new (&storage_.error) Error(other.storage_.error);
            }
        }
        return *this;
    }
    ~Result() { destroy(); }

    bool ok() const { return ok_; }
    explicit operator bool() const { return ok_; }

    T& value() & {
        GRIM_ASSERTF(ok_, "Result::value() on error: %s", storage_.error.message);
        return storage_.value;
    }
    const T& value() const& {
        GRIM_ASSERTF(ok_, "Result::value() on error: %s", storage_.error.message);
        return storage_.value;
    }
    T&& value() && {
        GRIM_ASSERTF(ok_, "Result::value() on error: %s", storage_.error.message);
        return std::move(storage_.value);
    }
    T* operator->() { return &value(); }
    const T* operator->() const { return &value(); }
    T& operator*() & { return value(); }
    const T& operator*() const& { return value(); }

    T value_or(const T& fallback) const& { return ok_ ? storage_.value : fallback; }
    T value_or(T&& fallback) && { return ok_ ? std::move(storage_.value) : std::move(fallback); }

    const Error& error() const {
        GRIM_ASSERT(!ok_);
        return storage_.error;
    }
    ErrorCode code() const { return ok_ ? ErrorCode::None : storage_.error.code; }

private:
    void destroy() {
        if (ok_) storage_.value.~T();
    }

    union Storage {
        Storage() {}
        Storage(const Storage&) = delete;  // Result constructs and destroys the active member itself
        Storage& operator=(const Storage&) = delete;
        ~Storage() {}
        T value;
        Error error;
    } storage_;
    bool ok_;
};

template <>
class [[nodiscard]] Result<void> {
public:
    Result() = default;  // success
    // NOLINTNEXTLINE(google-explicit-constructor,hicpp-explicit-conversions): implicit failure by design
    Result(const Error& error) : error_(error) {}

    static Result success() { return Result(); }

    bool ok() const { return error_.code == ErrorCode::None; }
    explicit operator bool() const { return ok(); }
    const Error& error() const {
        GRIM_ASSERT(!ok());
        return error_;
    }
    ErrorCode code() const { return error_.code; }

private:
    Error error_{};
};

using Status = Result<void>;

}  // namespace grim

// Evaluates a Status/Result expression and returns its Error from the
// enclosing function (which must return a Status or Result) on failure.
#define GRIM_TRY(expr)                                                                     \
    do {                                                                                   \
        auto&& GRIM_UNIQUE_NAME(grim_try_) = (expr);                                       \
        if (!GRIM_UNIQUE_NAME(grim_try_).ok()) return GRIM_UNIQUE_NAME(grim_try_).error(); \
    } while (0)
