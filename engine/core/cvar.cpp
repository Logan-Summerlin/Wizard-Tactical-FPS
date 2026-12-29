// Console variable registry (see cvar.h).
#include "engine/core/cvar.h"

#include <algorithm>
#include <climits>
#include <cstring>
#include <new>

#include "engine/core/array.h"
#include "engine/core/cmd.h"
#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/math_scalar.h"
#include "engine/core/name_index.h"
#include "engine/core/string_util.h"

namespace grim {

namespace {
constexpr usize kMaxCvars = 4096;     // index slots (power of two)
constexpr usize kMaxUserCvars = 256;  // runtime-created cvars

struct UserCvarSlot {
    alignas(Cvar) unsigned char storage[sizeof(Cvar)];
    char name[Cvar::kMaxNameLength];
    char default_value[Cvar::kMaxValueLength];
    bool used;
};

// Zero-initialised POD state: valid before any static constructor runs.
UserCvarSlot g_user_cvars[kMaxUserCvars];
bool g_cheats_allowed = false;
bool g_replicated_locked = false;
}  // namespace

struct CvarRegistry {
    Cvar* head;
    Cvar* tail;
    u32 count;
    detail::NameIndex<Cvar, kMaxCvars> index;

    static CvarRegistry& get();

    void add(Cvar* cvar) {
        if (!cvar_is_valid_name(cvar->name_)) {
            log_error("Cvar '%s': invalid name, not registered", cvar->name_);
            return;
        }
        cvar->name_hash_ = detail::name_hash(cvar->name_);
        if (index.find(cvar->name_, cvar->name_hash_)) {
            log_error("Cvar '%s' registered twice; the second definition is ignored", cvar->name_);
            return;
        }
        if (!index.insert(cvar, cvar->name_hash_)) {
            log_error("Cvar table full (%zu); '%s' not registered", kMaxCvars, cvar->name_);
            return;
        }
        cvar->prev_ = tail;
        cvar->next_ = nullptr;
        if (tail) {
            tail->next_ = cvar;
        } else {
            head = cvar;
        }
        tail = cvar;
        ++count;
        cvar->registered_ = true;
    }

    void remove(Cvar* cvar) {
        if (!cvar->registered_) return;
        index.remove(cvar, cvar->name_hash_);
        if (cvar->prev_) {
            cvar->prev_->next_ = cvar->next_;
        } else {
            head = cvar->next_;
        }
        if (cvar->next_) {
            cvar->next_->prev_ = cvar->prev_;
        } else {
            tail = cvar->prev_;
        }
        cvar->next_ = cvar->prev_ = nullptr;
        --count;
        cvar->registered_ = false;
    }
};

namespace {
CvarRegistry g_cvar_registry;  // aggregate of zeroes: constant-initialised
}

CvarRegistry& CvarRegistry::get() { return g_cvar_registry; }

// ---- Cvar ----

Cvar::Cvar(const char* name, const char* default_value, u32 flags, const char* help, f32 min_value, f32 max_value)
    : name_(name ? name : ""),
      default_(default_value ? default_value : ""),
      help_(help ? help : ""),
      flags_(flags),
      min_(min_value),
      max_(max_value),
      f_(0.0f),
      i_(0),
      b_(false) {
    value_[0] = '\0';
    apply(default_, false);
    CvarRegistry::get().add(this);
}

Cvar::~Cvar() { CvarRegistry::get().remove(this); }

bool Cvar::is_baseline() const { return has_baseline_ ? hash_string(view()) == baseline_hash_ : is_default(); }

bool Cvar::is_default() const {
    if (std::strcmp(value_, default_) == 0) return true;
    f32 def = 0.0f;
    if (numeric_ && parse_f32(trim(std::string_view(default_)), &def)) {
        if (has_range()) def = clamp(def, min_, max_);
        return f() == def;
    }
    return false;
}

void Cvar::set(const char* value) { set(value ? std::string_view(value) : std::string_view()); }
void Cvar::set(std::string_view value) {
    // A setting with a range is a number: "2,5" must not become 0, below the smallest value allowed.
    f32 number = 0.0f;
    bool word = false;
    const std::string_view text = trim(value);
    if (has_range() && !parse_f32(text, &number) && value != std::string_view(default_)) {
        if (!parse_bool(text, &word)) {
            log_warn("%s: '%.*s' is not a number; it stays %s", name_, static_cast<int>(value.size()), value.data(),
                     value_);
            return;
        }
        value = word ? "1" : "0";
    }
    set_ = true;
    apply(value, true);
}

void Cvar::set_f(f32 value) {
    char buffer[64];
    str_format_float(buffer, sizeof(buffer), value);
    set(std::string_view(buffer));
}

void Cvar::set_i(i32 value) {
    char buffer[32];
    str_format(buffer, sizeof(buffer), "%d", value);
    set(std::string_view(buffer));
}

void Cvar::reset() {
    set_ = false;
    apply(default_, true);
}

void Cvar::apply(std::string_view value, bool notify) {
    char buffer[kMaxValueLength];
    str_copy(buffer, sizeof(buffer), value);

    f32 fv = 0.0f;
    i32 iv = 0;
    bool bv = false;
    const std::string_view text = trim(std::string_view(buffer));
    const bool numeric = parse_f32(text, &fv);
    if (numeric) {
        if (has_range() && (fv < min_ || fv > max_)) {
            fv = clamp(fv, min_, max_);
            str_format_float(buffer, sizeof(buffer), fv);
        }
        i32 exact = 0;
        if (parse_i32(trim(std::string_view(buffer)), &exact)) {
            iv = exact;
        } else if (fv >= 2147483520.0f) {
            iv = INT_MAX;
        } else if (fv <= -2147483648.0f) {
            iv = INT_MIN;
        } else {
            iv = static_cast<i32>(fv);  // truncation toward zero
        }
        bv = fv != 0.0f;
    } else {
        bool parsed = false;
        bv = parse_bool(text, &parsed) && parsed;
    }

    const bool changed = std::strcmp(buffer, value_) != 0;
    if (notify && !changed) return;
    std::memcpy(value_, buffer, sizeof(value_));
    length_ = static_cast<u32>(std::strlen(value_));
    numeric_ = numeric;
    f_.store(fv, std::memory_order_relaxed);
    i_.store(iv, std::memory_order_relaxed);
    b_.store(bv, std::memory_order_relaxed);
    if (notify) {
        ++modified_count_;
        if (on_change_) on_change_(*this);
    }
}

// ---- Registry API ----

const char* cvar_source_name(CvarSource source) {
    switch (source) {
        case CvarSource::Code: return "code";
        case CvarSource::Console: return "console";
        case CvarSource::Config: return "config";
        case CvarSource::CommandLine: return "command line";
        case CvarSource::Server: return "server";
    }
    return "unknown";
}

bool cvar_is_valid_name(std::string_view name) {
    if (name.empty() || name.size() >= Cvar::kMaxNameLength) return false;
    if (is_digit_ascii(name[0]) || name[0] == '.') return false;
    for (char c : name) {
        if (!(is_alpha_ascii(c) || is_digit_ascii(c) || c == '_' || c == '.' || c == '+' || c == '-')) return false;
    }
    return true;
}

Cvar* cvar_find(std::string_view name) { return CvarRegistry::get().index.find(name); }

Cvar* cvar_create_user(std::string_view name, std::string_view value, u32 extra_flags) {
    if (Cvar* existing = cvar_find(name)) return existing;
    if (!cvar_is_valid_name(name)) {
        log_warn("Invalid cvar name '%.*s'", static_cast<int>(name.size()), name.data());
        return nullptr;
    }
    if (cmd_exists(name)) {
        log_warn("'%.*s' is a command, not a cvar", static_cast<int>(name.size()), name.data());
        return nullptr;
    }
    for (UserCvarSlot& slot : g_user_cvars) {
        if (slot.used) continue;
        str_copy(slot.name, sizeof(slot.name), name);
        str_copy(slot.default_value, sizeof(slot.default_value), value);
        slot.used = true;
        return new (slot.storage)
            Cvar(slot.name, slot.default_value, CVAR_USER_CREATED | extra_flags, "User-created variable");
    }
    log_warn("Too many user cvars (%zu); '%.*s' not created", kMaxUserCvars, static_cast<int>(name.size()),
             name.data());
    return nullptr;
}

void cvar_destroy_user_cvars() {
    for (UserCvarSlot& slot : g_user_cvars) {
        if (!slot.used) continue;
        std::launder(reinterpret_cast<Cvar*>(slot.storage))->~Cvar();  // unregisters
        slot.used = false;
    }
}

bool cvar_set(std::string_view name, std::string_view value, CvarSource source) {
    Cvar* cvar = cvar_find(name);
    if (!cvar) {
        if (source == CvarSource::Console || source == CvarSource::Config || source == CvarSource::CommandLine) {
            return cvar_create_user(name, value) != nullptr;
        }
        log_warn("Unknown cvar '%.*s' (set from %s)", static_cast<int>(name.size()), name.data(),
                 cvar_source_name(source));
        return false;
    }
    if (source != CvarSource::Code) {
        if (cvar->has_flag(CVAR_READONLY)) {
            log_warn("%s is read-only", cvar->name());
            return false;
        }
        if (source == CvarSource::Server) {
            if (!cvar->has_flag(CVAR_REPLICATED)) {
                log_warn("Server tried to set non-replicated cvar %s; refused", cvar->name());
                return false;
            }
        } else {
            if (cvar->has_flag(CVAR_CHEAT) && !g_cheats_allowed) {
                log_warn("%s is cheat protected (requires sv_cheats 1)", cvar->name());
                return false;
            }
            if (cvar->has_flag(CVAR_REPLICATED) && g_replicated_locked) {
                log_warn("%s is controlled by the server", cvar->name());
                return false;
            }
        }
    }
    cvar->set(value);
    return true;
}

void cvar_for_each(void (*fn)(Cvar& cvar, void* user), void* user) {
    Cvar* cvar = CvarRegistry::get().head;
    while (cvar) {
        Cvar* next = cvar->next();
        fn(*cvar, user);
        cvar = next;
    }
}

void cvar_write_archive(TextBuilder& out) {
    Array<Cvar*> list(MemTag::Console);
    cvar_for_each([&](Cvar& c) {
        if (c.has_flag(CVAR_SECRET) || !c.has_flag(CVAR_ARCHIVE)) return;
        if (!c.has_flag(CVAR_USER_CREATED) && c.is_baseline()) return;
        list.push_back(&c);
    });
    std::sort(list.begin(), list.end(),
              [](const Cvar* a, const Cvar* b) { return str_icompare(a->name(), b->name()) < 0; });
    char value[Cvar::kMaxValueLength];
    for (Cvar* c : list) {
        str_copy(value, sizeof(value), c->view());
        for (char* p = value; *p; ++p) {
            if (*p == '"') *p = '\'';
            if (*p == '\n' || *p == '\r') *p = ' ';
        }
        out.appendf("seta %s \"%s\"\n", c->name(), value);
    }
}

void cvar_set_archive_baseline(bool record) {
    cvar_for_each([record](Cvar& c) {
        c.has_baseline_ = record;
        c.baseline_hash_ = record ? hash_string(c.view()) : 0;
    });
}

void cvar_reset_all() {
    cvar_for_each([](Cvar& c) { c.reset(); });
}

void cvar_set_cheats_allowed(bool allowed) {
    if (g_cheats_allowed == allowed) return;
    g_cheats_allowed = allowed;
    if (!allowed) {
        cvar_for_each([](Cvar& c) {
            if (c.has_flag(CVAR_CHEAT)) c.reset();
        });
    }
}

bool cvar_cheats_allowed() { return g_cheats_allowed; }
void cvar_set_replicated_locked(bool locked) { g_replicated_locked = locked; }

}  // namespace grim
