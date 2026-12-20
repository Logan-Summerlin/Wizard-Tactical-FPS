// Console variables (PROJECT_PLAN 5.9).
//
// Declare cvars as namespace-scope objects; they register themselves during
// static initialisation (an intrusive list plus a fixed hash index, no
// allocation, independent of the construction order of other globals):
//
//   static grim::Cvar sv_gravity("sv_gravity", "800",
//                                grim::CVAR_REPLICATED | grim::CVAR_SERVER,
//                                "Gravity in units/s^2", 0.0f, 10000.0f);
//   ...
//   f32 g = sv_gravity.f();
//
// To share a cvar between translation units declare it `extern grim::Cvar x;`
// in a header and define it in exactly one .cpp.
//
// Values are stored as text (max 255 chars). Every set() parses the text once
// and caches the numeric forms read by f()/i()/b(): non-numeric text yields
// 0, except that "true/yes/on" read as b() == true. If a numeric range is
// given, numeric values are clamped into it (and the stored text is rewritten).
//
// Code calls set*() directly. Text from the console, configs, the command
// line or the server goes through cvar_set(), which enforces flags:
//   READONLY  only CvarSource::Code may change it
//   CHEAT     requires cvar_set_cheats_allowed(true) (wired to sv_cheats)
//             unless the source is Code; turning cheats off resets cheat cvars
//   REPLICATED  Server source may change it; while cvar_set_replicated_locked
//             (true) (connected client) local sources may not
//   Server source may ONLY change REPLICATED cvars (anti-abuse, PROJECT_PLAN 17)
// Unknown names set from the Console, a Config or the CommandLine create a
// user cvar (CVAR_USER_CREATED) from a fixed pool of 256; Code and Server
// sources are refused (logged).
//
// The cvar system is single-threaded (main thread), except that f()/i()/b()
// may be read from any thread (atomic caches).
#pragma once

#include <atomic>
#include <string_view>

#include "engine/core/types.h"

namespace grim {

class TextBuilder;

enum CvarFlags : u32 {
    CVAR_SECRET = 1u << 9,  // Never print or persist
    CVAR_NONE = 0,
    CVAR_ARCHIVE = 1u << 0,             // saved to config.cfg by cvar_write_archive
    CVAR_CHEAT = 1u << 1,               // needs sv_cheats 1
    CVAR_REPLICATED = 1u << 2,          // server pushes the value to clients
    CVAR_USERINFO = 1u << 3,            // sent to the server as client info
    CVAR_COMPETITIVE_LOCKED = 1u << 4,  // clamped on ranked servers
    CVAR_READONLY = 1u << 5,            // only code can change it
    CVAR_DEVELOPER = 1u << 6,           // hidden from lists unless developer >= 1
    CVAR_SERVER = 1u << 7,              // server-side setting (informational)
    CVAR_USER_CREATED = 1u << 8,        // created at runtime by set/seta/console
};

enum class CvarSource : u8 { Code, Console, Config, CommandLine, Server };

const char* cvar_source_name(CvarSource source);

class Cvar {
public:
    static constexpr usize kMaxValueLength = 256;  // including the terminator
    static constexpr usize kMaxNameLength = 64;    // including the terminator

    using ChangeFn = void (*)(Cvar& cvar);

    // `name`, `default_value` and `help` must have static storage duration.
    Cvar(const char* name, const char* default_value, u32 flags, const char* help, f32 min_value = -FLT_MAX,
         f32 max_value = FLT_MAX);
    ~Cvar();
    Cvar(const Cvar&) = delete;
    Cvar& operator=(const Cvar&) = delete;

    f32 f() const { return f_.load(std::memory_order_relaxed); }
    i32 i() const { return i_.load(std::memory_order_relaxed); }
    bool b() const { return b_.load(std::memory_order_relaxed); }
    const char* str() const { return value_; }
    std::string_view view() const { return std::string_view(value_, length_); }
    const char* name() const { return name_; }
    const char* help() const { return help_; }
    const char* default_value() const { return default_; }
    u32 flags() const { return flags_; }
    bool has_flag(u32 flag) const { return (flags_ & flag) != 0; }
    // Incremented on every change of the value (starts at 0).
    u32 modified_count() const { return modified_count_; }
    bool is_numeric() const { return numeric_; }
    bool has_range() const { return min_ != -FLT_MAX || max_ != FLT_MAX; }
    f32 min_value() const { return min_; }
    f32 max_value() const { return max_; }
    bool is_default() const;
    // The value cvar_write_archive leaves out: the default, or the value
    // recorded by cvar_set_archive_baseline(true).
    bool is_baseline() const;

    // Direct (code) setters: never refused, but clamped to the range.
    void set(const char* value);
    void set(std::string_view value);
    void set_f(f32 value);
    void set_i(i32 value);
    void reset();

    // Called after every change of the value (not on construction).
    void set_on_change(ChangeFn fn) { on_change_ = fn; }

    // Internal: flag edits used by seta and the user cvar pool.
    void add_flags(u32 flags) { flags_ |= flags; }
    // Next cvar in registration order (prefer cvar_for_each).
    Cvar* next() const { return next_; }

private:
    friend struct CvarRegistry;
    friend void cvar_set_archive_baseline(bool record);

    void apply(std::string_view value, bool notify);

    const char* name_;
    const char* default_;
    const char* help_;
    u32 flags_;
    f32 min_;
    f32 max_;
    std::atomic<f32> f_;
    std::atomic<i32> i_;
    std::atomic<bool> b_;
    bool numeric_ = false;
    bool registered_ = false;
    u32 modified_count_ = 0;
    u32 length_ = 0;
    bool has_baseline_ = false;
    u64 baseline_hash_ = 0;  // hash_string of the recorded baseline value
    u64 name_hash_ = 0;
    ChangeFn on_change_ = nullptr;
    Cvar* next_ = nullptr;
    Cvar* prev_ = nullptr;
    char value_[kMaxValueLength];
};

// Case-insensitive lookup.
Cvar* cvar_find(std::string_view name);

// Sets a cvar from text, enforcing flags for `source` (see top of file).
// Returns false (and logs why) when the change is refused.
bool cvar_set(std::string_view name, std::string_view value, CvarSource source);

// Creates (or returns the existing) user cvar. Returns nullptr if the pool is
// full or the name is invalid.
Cvar* cvar_create_user(std::string_view name, std::string_view value, u32 extra_flags = 0);
// Unregisters every user-created cvar and empties the pool (tests and fuzz
// targets: nothing from one run may leak into the next). Pointers to user
// cvars become invalid; engine cvars are untouched. Main thread only.
void cvar_destroy_user_cvars();

// Invokes fn for every registered cvar (registration order).
void cvar_for_each(void (*fn)(Cvar& cvar, void* user), void* user);
template <typename F>
void cvar_for_each(F&& fn) {
    cvar_for_each([](Cvar& c, void* u) { (*static_cast<F*>(u))(c); }, &fn);
}
u32 cvar_count();

// Appends `seta name "value"` lines (sorted by name) for every ARCHIVE cvar
// whose value differs from its baseline (its default, see below). User-created
// ARCHIVE cvars are always written. Double quotes inside values are replaced
// by single quotes.
void cvar_write_archive(TextBuilder& out);
// true: records every cvar's current value as its baseline. A host calls it
// after its defaults config (a game's default.cfg) and before the user's saved
// settings, so a setting the user changed back to the registered default, but
// that the defaults config sets otherwise, is still saved. false: the
// registered defaults are the baselines again.
void cvar_set_archive_baseline(bool record);

// Resets every cvar to its default (user cvars to their creation value).
void cvar_reset_all();

void cvar_set_cheats_allowed(bool allowed);
bool cvar_cheats_allowed();
void cvar_set_replicated_locked(bool locked);

// True for names usable as cvar/command/alias identifiers: 1..63 characters
// from [A-Za-z0-9_.+-], not starting with a digit or '.'.
bool cvar_is_valid_name(std::string_view name);

// "developer" cvar (log.cpp): 0 off, 1 debug output and developer cvars,
// 2 adds trace output.
extern Cvar developer;

}  // namespace grim
