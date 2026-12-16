// Entity schema: parser for entities.gdf and the checks of map entities
// against it (see entity_schema.h).
#include "engine/core/entity_schema.h"

#include <cmath>
#include <cstdarg>

#include "engine/core/string_util.h"

namespace grim {

namespace {

constexpr const char* kTypeNames[static_cast<usize>(SchemaFieldType::Count)] = {
    "string", "integer", "float",  "choices", "color255", "target_source", "target_destination",
    "sprite", "sound",   "studio",
};

bool type_from_name(std::string_view s, SchemaFieldType* out) {
    for (usize i = 0; i < static_cast<usize>(SchemaFieldType::Count); ++i) {
        if (s == kTypeNames[i]) {
            *out = static_cast<SchemaFieldType>(i);
            return true;
        }
    }
    return false;
}

bool is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool is_digit(char c) { return c >= '0' && c <= '9'; }

// [A-Za-z_][A-Za-z0-9_]* -- class, base and key names.
bool is_name(std::string_view s) {
    if (s.empty() || s.size() > 63 || !(is_alpha(s.front()) || s.front() == '_')) return false;
    for (const char c : s) {
        if (!is_alpha(c) && !is_digit(c) && c != '_') return false;
    }
    return true;
}

// Text that can sit between FGD double quotes: no quotes, no control characters.
bool is_fgd_text(std::string_view s) {
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (ch == '"' || c < 0x20 || c == 0x7F) return false;
    }
    return true;
}

// Text for a // comment line: no control characters.
bool is_comment_text(std::string_view s) {
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (c < 0x20 || c == 0x7F) return false;
    }
    return true;
}

bool parse_number(std::string_view s, f64* out) {
    f64 v = 0.0;
    if (!parse_f64(trim(s), &v) || !std::isfinite(v)) return false;
    *out = v;
    return true;
}

bool parse_integer(std::string_view s, i32* out) { return parse_i32(trim(s), out); }

// Splits `s` on spaces/tabs into at most `cap` tokens; returns the count
// (cap + 1 when there are more).
u32 split_words(std::string_view s, std::string_view* out, u32 cap) {
    u32 n = 0;
    usize i = 0;
    while (i < s.size()) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
        if (i >= s.size()) break;
        const usize start = i;
        while (i < s.size() && s[i] != ' ' && s[i] != '\t') ++i;
        if (n == cap) return cap + 1;
        out[n++] = s.substr(start, i - start);
    }
    return n;
}

bool is_resource_path(std::string_view s) {
    if (s.empty()) return true;  // "none"
    if (s.front() == '/') return false;
    for (usize i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' || s[i] == ':') return false;
        if (s[i] == '.' && i + 1 < s.size() && s[i + 1] == '.') return false;
    }
    return true;
}

}  // namespace

const char* schema_field_type_name(SchemaFieldType type) {
    const auto i = static_cast<usize>(type);
    return i < static_cast<usize>(SchemaFieldType::Count) ? kTypeNames[i] : "?";
}

const char* schema_class_kind_fgd(SchemaClassKind kind) {
    switch (kind) {
        case SchemaClassKind::Base: return "BaseClass";
        case SchemaClassKind::Point: return "PointClass";
        case SchemaClassKind::Solid: return "SolidClass";
    }
    return "?";
}

// ---- Value checks ------------------------------------------------------------------------

bool entity_schema_check_value(const EntitySchema& schema, const SchemaField& field, std::string_view value, char* why,
                               usize why_cap, bool* out_of_range) {
    *out_of_range = false;
    f64 number = 0.0;
    bool numeric = false;
    switch (field.type) {
        case SchemaFieldType::Integer: {
            // Whole numbers in i32 range, also written as "90.0" (the game
            // reads integers through value_i32 / value_angles, which accept them).
            f64 v = 0.0;
            if (!parse_number(value, &v) || v != std::floor(v) || v < -2147483648.0 || v > 2147483647.0) {
                str_format(why, why_cap, "expects an integer, got \"%.*s\"",
                           static_cast<int>(value.size() > 40 ? 40 : value.size()), value.data());
                return false;
            }
            number = v;
            numeric = true;
            break;
        }
        case SchemaFieldType::Float:
            if (!parse_number(value, &number)) {
                str_format(why, why_cap, "expects a number, got \"%.*s\"",
                           static_cast<int>(value.size() > 40 ? 40 : value.size()), value.data());
                return false;
            }
            numeric = true;
            break;
        case SchemaFieldType::Choices: {
            i32 as_int = 0;
            const bool int_value = parse_integer(value, &as_int);
            for (const SchemaChoice& c : schema.choices(field)) {
                i32 c_int = 0;
                if (c.value == value || (int_value && parse_integer(c.value, &c_int) && c_int == as_int)) return true;
            }
            str_format(why, why_cap, "\"%.*s\" is not one of the %u choices",
                       static_cast<int>(value.size() > 40 ? 40 : value.size()), value.data(), field.choice_count);
            return false;
        }
        case SchemaFieldType::Color255: {
            std::string_view parts[4];
            const u32 n = split_words(value, parts, 3);
            bool ok = n == 3;
            for (u32 i = 0; ok && i < 3; ++i) {
                f64 c = 0.0;
                ok = parse_number(parts[i], &c) && c >= 0.0 && c <= 255.0;
            }
            if (!ok) {
                str_format(why, why_cap, "expects \"r g b\" with 0-255 components, got \"%.*s\"",
                           static_cast<int>(value.size() > 40 ? 40 : value.size()), value.data());
            }
            return ok;
        }
        case SchemaFieldType::TargetSource:
        case SchemaFieldType::TargetDestination: return true;
        case SchemaFieldType::Sprite:
        case SchemaFieldType::Sound:
        case SchemaFieldType::Studio:
            if (!is_resource_path(value)) {
                str_format(why, why_cap, "resource path \"%.*s\" may not use '\\', ':', \"..\" or a leading '/'",
                           static_cast<int>(value.size() > 40 ? 40 : value.size()), value.data());
                return false;
            }
            return true;
        case SchemaFieldType::String:
        case SchemaFieldType::Count: return true;
    }
    if (numeric && ((field.has_min && number < field.min) || (field.has_max && number > field.max))) {
        *out_of_range = true;
        str_format(why, why_cap, "%.*s is outside %g..%g", static_cast<int>(value.size() > 24 ? 24 : value.size()),
                   value.data(), field.has_min ? field.min : -HUGE_VAL, field.has_max ? field.max : HUGE_VAL);
    }
    return true;
}

// ---- Parser ----------------------------------------------------------------------------------

class EntitySchemaParser {
public:
    EntitySchemaParser(EntitySchema& schema, const char* source) : s_(schema), source_(source) {}

    Status run() {
        const GdfNode* version = nullptr;
        std::string_view section;
        for (const GdfNode& n : s_.doc_.root().children()) {
            if (n.key == "schema") {
                if (version) return error(n, "repeated key");
                version = &n;
                u32 v = 0;
                if (!plain(n, 1) || !parse_u32(n.value(0), &v) || v == 0)
                    return error(n, "expects one positive integer");
                if (v > kEntitySchemaVersion) {
                    return make_error(ErrorCode::Unsupported,
                                      "%s:%u: schema version %u is newer than this engine reads (%u)", source_, n.line,
                                      v, kEntitySchemaVersion);
                }
            } else if (n.key == "note") {
                if (!plain(n, 1) || !is_comment_text(n.value(0)))
                    return error(n, "expects one string without control characters");
                s_.notes_.push_back(n.value(0));
            } else if (n.key == "section") {
                if (!plain(n, 1) || n.value(0).empty() || !is_fgd_text(n.value(0)))
                    return error(n, "expects one non-empty title");
                if (!section.empty()) return error(n, "two sections without a class between them");
                section = n.value(0);
            } else if (n.key == "base" || n.key == "class") {
                if (!version) return error(n, "'schema <version>' must come first");
                GRIM_TRY(parse_class(n, section));
                section = {};
            } else if (n.key == "asset") {
                if (!version) return error(n, "'schema <version>' must come first");
                GRIM_TRY(parse_asset(n));
            } else {
                return error(n, "unknown top-level key (expected schema, note, section, asset, base or class)");
            }
        }
        if (!version) return make_error(ErrorCode::InvalidArgument, "%s:1: missing 'schema <version>' line", source_);
        if (!section.empty())
            return make_error(ErrorCode::InvalidArgument, "%s: section \"%.*s\" has no class after it", source_,
                              static_cast<int>(section.size() > 40 ? 40 : section.size()), section.data());
        return {};
    }

private:
    static bool plain(const GdfNode& n, usize values) {
        return n.value_count() == values && !n.has_block && !n.has_list;
    }

    Error error(const GdfNode& n, const char* what) const {
        return make_error(ErrorCode::InvalidArgument, "%s:%u: %.*s: %s", source_, n.line,
                          static_cast<int>(n.key.size() > 40 ? 40 : n.key.size()), n.key.data(), what);
    }

    bool parse_bool_value(const GdfNode& n, bool* out) const { return plain(n, 1) && parse_bool(n.value(0), out); }

    // The keys a class block may hold only once (size and color record that in
    // the class itself).
    struct ClassKeysSeen {
        bool base = false;
        bool help = false;
        bool model = false;
        bool hidden = false;
    };

    Status parse_class(const GdfNode& n, std::string_view section) {
        SchemaClass cls;
        cls.line = n.line;
        cls.section = section;
        const bool is_base = n.key == "base";
        GRIM_TRY(parse_class_header(n, is_base, &cls));

        cls.first_base = static_cast<u32>(s_.bases_.size());
        cls.first_field = static_cast<u32>(s_.fields_.size());
        cls.first_flag = static_cast<u32>(s_.flags_.size());
        ClassKeysSeen seen;
        for (const GdfNode& c : n.children()) GRIM_TRY(parse_class_key(c, is_base, &cls, &seen));
        cls.base_count = static_cast<u32>(s_.bases_.size()) - cls.first_base;
        flatten_ancestors(&cls);
        cls.field_count = static_cast<u32>(s_.fields_.size()) - cls.first_field;
        cls.flag_count = static_cast<u32>(s_.flags_.size()) - cls.first_flag;
        s_.classes_.push_back(cls);
        return {};
    }

    // The statement that opens a class, 'base <Name> {' or
    // 'class <name> point|solid {': sets the kind and the name of `cls`.
    Status parse_class_header(const GdfNode& n, bool is_base, SchemaClass* cls) const {
        if (is_base) {
            if (n.value_count() != 1 || !n.has_block || n.has_list) return error(n, "expects 'base <Name> { ... }'");
            cls->kind = SchemaClassKind::Base;
        } else {
            if (n.value_count() != 2 || !n.has_block || n.has_list) {
                return error(n, "expects 'class <name> point|solid { ... }'");
            }
            if (n.value(1) == "point") {
                cls->kind = SchemaClassKind::Point;
            } else if (n.value(1) == "solid") {
                cls->kind = SchemaClassKind::Solid;
            } else {
                return error(n, "kind must be 'point' or 'solid'");
            }
        }
        cls->name = n.value(0);
        if (!is_name(cls->name)) return error(n, "name must be [A-Za-z_][A-Za-z0-9_]* (63 max)");
        if (s_.find_class(cls->name)) return error(n, "class or base defined twice");
        return {};
    }

    // One statement of a class block.
    Status parse_class_key(const GdfNode& c, bool is_base, SchemaClass* cls, ClassKeysSeen* seen) {
        if (c.key == "base") return parse_class_bases(c, *cls, seen);
        const Result<bool> handled = parse_class_editor_key(c, is_base, cls, seen);
        GRIM_TRY(handled);
        if (handled.value()) return {};
        if (c.key == "field") return parse_field(c, *cls);
        if (c.key == "flag") return parse_flag(c, *cls);
        if (c.key == "role") return parse_role(c, is_base, cls);
        return error(c, "unknown key (expected base, help, size, color, editor_model, hidden, role, field or flag)");
    }

    // 'role spawn_point|nav_blocker' (repeatable for different roles).
    Status parse_role(const GdfNode& c, bool is_base, SchemaClass* cls) const {
        if (is_base) return error(c, "roles belong to classes, not bases");
        if (!plain(c, 1)) return error(c, "expects one role: spawn_point or nav_blocker");
        u32 bit = 0;
        if (c.value(0) == "spawn_point") {
            bit = kRoleSpawnPoint;
        } else if (c.value(0) == "nav_blocker") {
            bit = kRoleNavBlocker;
        } else {
            return error(c, "unknown role (expected spawn_point or nav_blocker)");
        }
        if (bit == kRoleNavBlocker && cls->kind != SchemaClassKind::Solid)
            return error(c, "nav_blocker needs a solid class");
        if ((cls->roles & bit) != 0) return error(c, "repeated role");
        cls->roles |= bit;
        return {};
    }

    // 'base <Name>...' inside a class block: appends the class indices of the
    // named bases to the schema's base table.
    Status parse_class_bases(const GdfNode& c, const SchemaClass& cls, ClassKeysSeen* seen) {
        if (seen->base) return error(c, "repeated key");
        seen->base = true;
        if (c.value_count() == 0 || c.has_block || c.has_list) return error(c, "expects one or more base names");
        for (const std::string_view b : c.values) {
            const SchemaClass* bc = s_.find_class(b);
            if (!bc || bc->kind != SchemaClassKind::Base) return error(c, "names a base not defined above");
            for (u32 i = cls.first_base; i < s_.bases_.size(); ++i) {
                if (s_.classes_[s_.bases_[i]].name == b) return error(c, "lists a base twice");
            }
            s_.bases_.push_back(static_cast<u32>(bc - s_.classes_.data()));
        }
        return {};
    }

    // The keys that say how the editor shows the class: help, size, color,
    // editor_model and hidden. Returns false when `c` is none of them.
    Result<bool> parse_class_editor_key(const GdfNode& c, bool is_base, SchemaClass* cls, ClassKeysSeen* seen) const {
        if (c.key == "help") {
            if (seen->help) return error(c, "repeated key");
            seen->help = true;
            if (!plain(c, 1) || !is_fgd_text(c.value(0))) return error(c, "expects one string without quotes");
            cls->help = c.value(0);
        } else if (c.key == "size") {
            if (cls->has_size) return error(c, "repeated key");
            if (!plain(c, 6)) return error(c, "expects six integers: mins xyz maxs xyz");
            for (usize i = 0; i < 6; ++i) {
                i32 v = 0;
                if (!parse_i32(c.value(i), &v)) return error(c, "expects six integers: mins xyz maxs xyz");
                cls->size[i] = c.value(i);
            }
            cls->has_size = true;
        } else if (c.key == "color") {
            if (cls->has_color) return error(c, "repeated key");
            if (!plain(c, 3)) return error(c, "expects three integers 0-255");
            for (usize i = 0; i < 3; ++i) {
                i32 v = 0;
                if (!parse_i32(c.value(i), &v) || v < 0 || v > 255) return error(c, "expects three integers 0-255");
                cls->color[i] = c.value(i);
            }
            cls->has_color = true;
        } else if (c.key == "editor_model") {
            if (seen->model) return error(c, "repeated key");
            seen->model = true;
            if (!plain(c, 1) || c.value(0).empty()) return error(c, "expects one expression string");
            for (const char ch : c.value(0)) {
                if (ch == '\n' || ch == '\r' || ch == '(' || ch == ')')
                    return error(c, "expression may not contain newlines or parentheses");
            }
            cls->editor_model = c.value(0);
        } else if (c.key == "hidden") {
            if (is_base) return error(c, "base classes are never offered by the editor");
            if (seen->hidden) return error(c, "repeated key");
            seen->hidden = true;
            if (!parse_bool_value(c, &cls->hidden)) return error(c, "expects true or false");
        } else {
            return false;
        }
        return true;
    }

    // Flattens the inheritance once: each base, then its own ancestor list
    // (already flat, bases are defined earlier), skipping classes seen.
    // Expects the base list of `cls` to be complete.
    void flatten_ancestors(SchemaClass* cls) {
        cls->first_ancestor = static_cast<u32>(s_.ancestors_.size());
        const auto add_ancestor = [&](u32 index) {
            for (u32 i = cls->first_ancestor; i < s_.ancestors_.size(); ++i) {
                if (s_.ancestors_[i] == index) return;
            }
            s_.ancestors_.push_back(index);
        };
        for (u32 i = cls->first_base; i < cls->first_base + cls->base_count; ++i) {
            const u32 b = s_.bases_[i];
            add_ancestor(b);
            const SchemaClass& bc = s_.classes_[b];
            for (u32 k = 0; k < bc.ancestor_count; ++k) add_ancestor(s_.ancestors_[bc.first_ancestor + k]);
        }
        cls->ancestor_count = static_cast<u32>(s_.ancestors_.size()) - cls->first_ancestor;
    }

    Status parse_field(const GdfNode& n, const SchemaClass& cls) {
        if (n.value_count() != 2 || n.has_list || !n.has_block)
            return error(n, "expects 'field <key> <type> { label ... }'");
        SchemaField f;
        f.line = n.line;
        f.name = n.value(0);
        if (!is_name(f.name)) return error(n, "key must be [A-Za-z_][A-Za-z0-9_]* (63 max)");
        if (f.name == "classname" || f.name == "spawnflags" || f.name == "origin") {
            return error(n, "classname, origin and spawnflags are implicit keys");
        }
        for (u32 i = cls.first_field; i < s_.fields_.size(); ++i) {
            if (s_.fields_[i].name == f.name) return error(n, "field defined twice in this class");
        }
        if (!type_from_name(n.value(1), &f.type)) {
            return error(n,
                         "unknown type (string integer float choices color255 target_source target_destination sprite "
                         "sound studio)");
        }
        f.first_choice = static_cast<u32>(s_.choices_.size());
        f.first_ref = static_cast<u32>(s_.refs_.size());
        FieldKeysSeen seen;
        for (const GdfNode& c : n.children()) GRIM_TRY(parse_field_key(c, &f, &seen));
        f.choice_count = static_cast<u32>(s_.choices_.size()) - f.first_choice;
        f.ref_count = static_cast<u32>(s_.refs_.size()) - f.first_ref;
        if (!seen.label) return error(n, "missing label");
        if (f.type == SchemaFieldType::Choices && f.choice_count == 0) return error(n, "choices field without choices");
        if (f.has_min && f.has_max && f.min > f.max) return error(n, "min is greater than max");
        const bool empty_default_ok = f.type == SchemaFieldType::String || f.type == SchemaFieldType::TargetSource ||
                                      f.type == SchemaFieldType::TargetDestination ||
                                      f.type == SchemaFieldType::Sprite || f.type == SchemaFieldType::Sound ||
                                      f.type == SchemaFieldType::Studio;
        if (f.has_default && f.default_value.empty() && !empty_default_ok) {
            return error(n, "an empty default is only allowed for string, target and resource fields");
        }
        if (f.has_default && !f.default_value.empty()) {
            char why[192];
            bool out_of_range = false;
            if (!entity_schema_check_value(s_, f, f.default_value, why, sizeof(why), &out_of_range) || out_of_range) {
                char what[224];
                str_format(what, sizeof(what), "default: %s", why);
                return error(n, what);
            }
        }
        s_.fields_.push_back(f);
        return {};
    }

    // The keys a field block may hold only once (default, min and max record that in the field).
    struct FieldKeysSeen {
        bool label = false;
        bool help = false;
        bool hidden = false;
        bool required = false;
    };

    // One statement of a field block.
    Status parse_field_key(const GdfNode& c, SchemaField* f, FieldKeysSeen* seen) {
        if (c.key == "label") {
            if (seen->label) return error(c, "repeated key");
            seen->label = true;
            if (!plain(c, 1) || c.value(0).empty() || !is_fgd_text(c.value(0)))
                return error(c, "expects one non-empty string without quotes");
            f->label = c.value(0);
        } else if (c.key == "help") {
            if (seen->help) return error(c, "repeated key");
            seen->help = true;
            if (!plain(c, 1) || !is_fgd_text(c.value(0))) return error(c, "expects one string without quotes");
            f->help = c.value(0);
        } else if (c.key == "default") {
            if (f->has_default) return error(c, "repeated key");
            if (!plain(c, 1) || !is_fgd_text(c.value(0))) return error(c, "expects one value without quotes");
            f->default_value = c.value(0);
            f->has_default = true;
        } else if (c.key == "min" || c.key == "max") {
            return parse_field_range(c, f);
        } else if (c.key == "hidden" || c.key == "required") {
            bool& once = c.key == "hidden" ? seen->hidden : seen->required;
            if (once) return error(c, "repeated key");
            once = true;
            if (!parse_bool_value(c, c.key == "hidden" ? &f->hidden : &f->required))
                return error(c, "expects true or false");
        } else if (c.key == "choice") {
            return parse_choice(c, *f);
        } else if (c.key == "refers") {
            return parse_ref(c, *f);
        } else {
            return error(c,
                         "unknown key (expected label, help, default, min, max, hidden, required, choice or refers)");
        }
        return {};
    }

    Status parse_field_range(const GdfNode& c, SchemaField* f) const {
        const bool is_min = c.key == "min";
        if (is_min ? f->has_min : f->has_max) return error(c, "repeated key");
        if (f->type != SchemaFieldType::Integer && f->type != SchemaFieldType::Float) {
            return error(c, "only integer and float fields have a range");
        }
        f64 v = 0.0;
        if (!plain(c, 1) || !parse_number(c.value(0), &v)) return error(c, "expects one number");
        (is_min ? f->min : f->max) = v;
        (is_min ? f->has_min : f->has_max) = true;
        return {};
    }

    Status parse_choice(const GdfNode& c, const SchemaField& f) {
        if (f.type != SchemaFieldType::Choices) return error(c, "only choices fields have choices");
        if (!plain(c, 2) || c.value(0).empty() || !is_fgd_text(c.value(0)) || c.value(1).empty() ||
            !is_fgd_text(c.value(1))) {
            return error(c, "expects 'choice <value> \"<label>\"'");
        }
        for (u32 i = f.first_choice; i < s_.choices_.size(); ++i) {
            if (s_.choices_[i].value == c.value(0)) return error(c, "choice value listed twice");
        }
        s_.choices_.push_back(SchemaChoice{c.value(0), c.value(1)});
        return {};
    }

    // 'refers <asset> [after <word>...]'.
    Status parse_ref(const GdfNode& c, const SchemaField& f) {
        if (c.has_block || c.has_list || c.value_count() == 0 || c.value_count() == 2 ||
            (c.value_count() > 2 && c.value(1) != "after")) {
            return error(c, "expects 'refers <asset> [after <word>...]'");
        }
        if (f.type != SchemaFieldType::String && f.type != SchemaFieldType::Sprite &&
            f.type != SchemaFieldType::Sound && f.type != SchemaFieldType::Studio) {
            return error(c, "only string, sprite, sound and studio fields refer to assets");
        }
        const SchemaAsset* asset = s_.find_asset(c.value(0));
        if (!asset) return error(c, "names an asset kind not declared above");
        SchemaRef ref;
        ref.asset = static_cast<u32>(asset - s_.assets_.data());
        for (u32 i = f.first_ref; i < s_.refs_.size(); ++i) {
            if (s_.refs_[i].asset == ref.asset) return error(c, "refers to the same asset kind twice");
        }
        ref.first_word = static_cast<u32>(s_.ref_words_.size());
        for (usize i = 2; i < c.value_count(); ++i) {
            if (!is_name(c.value(i))) return error(c, "after: words are [A-Za-z_][A-Za-z0-9_]*");
            s_.ref_words_.push_back(c.value(i));
        }
        ref.word_count = static_cast<u32>(s_.ref_words_.size()) - ref.first_word;
        s_.refs_.push_back(ref);
        return {};
    }

    // 'asset <name> { help ...  file <pattern>...  defined_in <gdf> <statement> }'.
    Status parse_asset(const GdfNode& n) {
        if (n.value_count() != 1 || !n.has_block || n.has_list) return error(n, "expects 'asset <name> { ... }'");
        SchemaAsset a;
        a.line = n.line;
        a.name = n.value(0);
        if (!is_name(a.name)) return error(n, "name must be [A-Za-z_][A-Za-z0-9_]* (63 max)");
        if (s_.find_asset(a.name)) return error(n, "asset kind defined twice");
        a.first_file = static_cast<u32>(s_.asset_files_.size());
        for (const GdfNode& c : n.children()) {
            if (c.key == "help") {
                if (!plain(c, 1) || !a.help.empty()) return error(c, "expects one string (once)");
                a.help = c.value(0);
            } else if (c.key == "file") {
                if (c.value_count() == 0 || c.has_block || c.has_list) return error(c, "expects one or more patterns");
                for (const std::string_view pattern : c.values) {
                    if (pattern.find("{}") == std::string_view::npos || !is_resource_path(pattern))
                        return error(c, "a pattern holds {} and is a relative path without '\\', ':' or \"..\"");
                    s_.asset_files_.push_back(pattern);
                }
            } else if (c.key == "defined_in") {
                if (!plain(c, 2) || !a.defined_in.empty() || c.value(0).empty() || !is_resource_path(c.value(0)) ||
                    !is_name(c.value(1))) {
                    return error(c, "expects 'defined_in <relative gdf path> <statement>' (once)");
                }
                a.defined_in = c.value(0);
                a.statement = c.value(1);
            } else {
                return error(c, "unknown key (expected help, file or defined_in)");
            }
        }
        a.file_count = static_cast<u32>(s_.asset_files_.size()) - a.first_file;
        if ((a.file_count == 0) == a.defined_in.empty()) return error(n, "needs either file patterns or defined_in");
        s_.assets_.push_back(a);
        return {};
    }

    Status parse_flag(const GdfNode& n, const SchemaClass& cls) {
        if ((n.value_count() != 2 && n.value_count() != 3) || n.has_block || n.has_list) {
            return error(n, "expects 'flag <bit> \"<label>\" [on|off]'");
        }
        SchemaFlag fl;
        if (!parse_u32(n.value(0), &fl.bit) || fl.bit == 0 || (fl.bit & (fl.bit - 1)) != 0) {
            return error(n, "bit must be a single power of two");
        }
        if (n.value(1).empty() || !is_fgd_text(n.value(1)))
            return error(n, "label must be a non-empty string without quotes");
        fl.label = n.value(1);
        if (n.value_count() == 3) {
            if (n.value(2) == "on") {
                fl.on = true;
            } else if (n.value(2) != "off") {
                return error(n, "default must be on or off");
            }
        }
        for (u32 i = cls.first_flag; i < s_.flags_.size(); ++i) {
            if (s_.flags_[i].bit == fl.bit) return error(n, "bit declared twice");
        }
        s_.flags_.push_back(fl);
        return {};
    }

    EntitySchema& s_;
    const char* source_;
};

// ---- EntitySchema ------------------------------------------------------------------------------

EntitySchema::EntitySchema(MemTag tag)
    : doc_(tag),
      classes_(tag),
      fields_(tag),
      choices_(tag),
      flags_(tag),
      bases_(tag),
      ancestors_(tag),
      notes_(tag),
      assets_(tag),
      asset_files_(tag),
      refs_(tag),
      ref_words_(tag) {}

void EntitySchema::clear() {
    doc_.clear();
    classes_.clear();
    fields_.clear();
    choices_.clear();
    flags_.clear();
    bases_.clear();
    ancestors_.clear();
    notes_.clear();
    assets_.clear();
    asset_files_.clear();
    refs_.clear();
    ref_words_.clear();
}

Status EntitySchema::parse(std::string_view text, const char* source_name) {
    clear();
    const char* source = source_name ? source_name : "entities.gdf";
    GRIM_TRY(gdf_parse(text, source, doc_));
    EntitySchemaParser parser(*this, source);
    Status st = parser.run();
    if (!st) clear();
    return st;
}

std::span<const SchemaField> EntitySchema::fields(const SchemaClass& cls) const {
    return fields_.span().subspan(cls.first_field, cls.field_count);
}

std::span<const SchemaFlag> EntitySchema::flags(const SchemaClass& cls) const {
    return flags_.span().subspan(cls.first_flag, cls.flag_count);
}

std::span<const SchemaChoice> EntitySchema::choices(const SchemaField& field) const {
    return choices_.span().subspan(field.first_choice, field.choice_count);
}

std::span<const std::string_view> EntitySchema::asset_files(const SchemaAsset& asset) const {
    return asset_files_.span().subspan(asset.first_file, asset.file_count);
}

std::span<const SchemaRef> EntitySchema::refs(const SchemaField& field) const {
    return refs_.span().subspan(field.first_ref, field.ref_count);
}

std::span<const std::string_view> EntitySchema::ref_words(const SchemaRef& ref) const {
    return ref_words_.span().subspan(ref.first_word, ref.word_count);
}

const SchemaAsset* EntitySchema::find_asset(std::string_view name) const {
    for (const SchemaAsset& a : assets_) {
        if (a.name == name) return &a;
    }
    return nullptr;
}

std::span<const u32> EntitySchema::bases(const SchemaClass& cls) const {
    return bases_.span().subspan(cls.first_base, cls.base_count);
}

std::span<const u32> EntitySchema::ancestors(const SchemaClass& cls) const {
    return ancestors_.span().subspan(cls.first_ancestor, cls.ancestor_count);
}

const SchemaClass* EntitySchema::find_class(std::string_view name) const {
    for (const SchemaClass& c : classes_) {
        if (c.name == name) return &c;
    }
    return nullptr;
}

const SchemaField* EntitySchema::find_field(const SchemaClass& cls, std::string_view key) const {
    for (const SchemaField& f : fields(cls)) {
        if (f.name == key) return &f;
    }
    for (const u32 a : ancestors(cls)) {
        for (const SchemaField& f : fields(classes_[a])) {
            if (f.name == key) return &f;
        }
    }
    return nullptr;
}

u32 EntitySchema::flag_mask(const SchemaClass& cls) const {
    u32 mask = 0;
    for (const SchemaFlag& f : flags(cls)) mask |= f.bit;
    for (const u32 a : ancestors(cls)) {
        for (const SchemaFlag& f : flags(classes_[a])) mask |= f.bit;
    }
    return mask;
}

// ---- Validation --------------------------------------------------------------------------------

namespace {

struct Reporter {
    SchemaDiagnosticFn fn;
    void* user;
    SchemaValidation result;

    void report(SchemaSeverity sev, const EntitySource& src, u32 e, std::string_view cls, std::string_view key,
                const char* fmt, ...) GRIM_PRINTF_FMT(7, 8) {
        SchemaDiagnostic d;
        d.severity = sev;
        d.entity = e;
        d.line = src.line(e);
        d.classname = cls;
        d.key = key;
        va_list args;
        va_start(args, fmt);
        str_formatv(d.message, sizeof(d.message), fmt, args);
        va_end(args);
        if (sev == SchemaSeverity::Error) {
            ++result.errors;
        } else {
            ++result.warnings;
        }
        if (fn) fn(d, user);
    }
};

bool starts_with(std::string_view s, std::string_view p) { return s.size() >= p.size() && s.substr(0, p.size()) == p; }

std::string_view last_value(const EntitySource& src, u32 e, std::string_view key) {
    std::string_view v;
    for (u32 p = 0; p < src.pair_count(e); ++p) {
        if (src.key(e, p) == key) v = src.value(e, p);
    }
    return v;
}

}  // namespace

SchemaValidation entity_schema_validate(const EntitySchema& schema, const EntitySource& source, SchemaDiagnosticFn fn,
                                        void* user) {
    Reporter r{fn, user, {}};
    const u32 count = source.entity_count();

    // Every name a target_source field declares, for the target check.
    Array<std::string_view> names(MemTag::Temp);
    for (u32 e = 0; e < count; ++e) {
        const SchemaClass* cls = schema.find_class(last_value(source, e, "classname"));
        if (!cls) continue;
        for (u32 p = 0; p < source.pair_count(e); ++p) {
            const SchemaField* f = schema.find_field(*cls, source.key(e, p));
            if (f && f->type == SchemaFieldType::TargetSource && !source.value(e, p).empty())
                names.push_back(source.value(e, p));
        }
    }

    for (u32 e = 0; e < count; ++e) {
        const std::string_view cname = last_value(source, e, "classname");
        if (cname.empty()) {
            r.report(SchemaSeverity::Error, source, e, cname, {}, "entity has no classname");
            continue;
        }
        const SchemaClass* cls = schema.find_class(cname);
        if (!cls) {
            r.report(SchemaSeverity::Error, source, e, cname, {}, "unknown entity class");
            continue;
        }
        if (cls->kind == SchemaClassKind::Base) {
            r.report(SchemaSeverity::Error, source, e, cname, {}, "a base class cannot be placed in a map");
            continue;
        }
        const u32 pairs = source.pair_count(e);
        for (u32 p = 0; p < pairs; ++p) {
            const std::string_view key = source.key(e, p);
            const std::string_view value = source.value(e, p);
            for (u32 q = p + 1; q < pairs; ++q) {
                if (source.key(e, q) == key) {
                    r.report(SchemaSeverity::Warning, source, e, cname, key, "key repeated; the last value wins");
                    break;
                }
            }
            if (key == "classname" || starts_with(key, "_tb_")) continue;
            if (key == "origin" && cls->kind == SchemaClassKind::Point) {
                std::string_view xyz[4];
                bool ok = split_words(value, xyz, 3) == 3;
                f64 v = 0.0;
                for (u32 i = 0; ok && i < 3; ++i) ok = parse_number(xyz[i], &v);
                if (!ok) r.report(SchemaSeverity::Error, source, e, cname, key, "expects three numbers \"x y z\"");
                continue;
            }
            if (key == "model" && cls->kind == SchemaClassKind::Solid && !schema.find_field(*cls, key)) continue;
            if (key == "spawnflags") {
                const u32 mask = schema.flag_mask(*cls);
                i32 v = 0;
                if (!parse_integer(value, &v) || v < 0) {
                    r.report(SchemaSeverity::Error, source, e, cname, key, "expects a non-negative integer");
                } else if ((static_cast<u32>(v) & ~mask) != 0) {
                    r.report(SchemaSeverity::Warning, source, e, cname, key, "bits 0x%x are not declared by the class",
                             static_cast<u32>(v) & ~mask);
                }
                continue;
            }
            const SchemaField* f = schema.find_field(*cls, key);
            if (!f) {
                r.report(SchemaSeverity::Warning, source, e, cname, key,
                         "key is not part of the class (ignored by the game)");
                continue;
            }
            char why[192];
            bool out_of_range = false;
            if (!entity_schema_check_value(schema, *f, value, why, sizeof(why), &out_of_range)) {
                r.report(SchemaSeverity::Error, source, e, cname, key, "%s", why);
                continue;
            }
            if (out_of_range) r.report(SchemaSeverity::Warning, source, e, cname, key, "%s (the game clamps it)", why);
            if (f->type == SchemaFieldType::TargetDestination && !value.empty()) {
                bool found = false;
                for (const std::string_view n : names) found = found || n == value;
                if (!found) {
                    r.report(SchemaSeverity::Error, source, e, cname, key, "target \"%.*s\" names no entity",
                             static_cast<int>(value.size() > 64 ? 64 : value.size()), value.data());
                }
            }
        }
        schema.for_each_field(*cls, [&](const SchemaField& f) {
            if (!f.required) return;
            for (u32 p = 0; p < pairs; ++p) {
                if (source.key(e, p) == f.name) return;
            }
            r.report(SchemaSeverity::Error, source, e, cname, f.name, "required key is missing");
        });
    }
    return r.result;
}

}  // namespace grim
