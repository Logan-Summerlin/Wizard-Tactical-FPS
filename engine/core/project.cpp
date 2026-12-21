// Project manifest: the strict game.gdf parser, the host check and the built-in fallback (see project.h).
#include "engine/core/project.h"

#include <iterator>

#include "engine/core/gdf.h"
#include "engine/core/string_util.h"

namespace grim {

namespace {

bool is_lower(char c) { return c >= 'a' && c <= 'z'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_alpha(char c) { return is_lower(c) || (c >= 'A' && c <= 'Z'); }

// Printable ASCII or any byte of a UTF-8 sequence; no control characters.
bool is_display_text(std::string_view s, usize max_length) {
    if (s.empty() || s.size() > max_length) return false;
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (c < 0x20 || c == 0x7F) return false;
    }
    return s.front() != ' ' && s.back() != ' ';
}

char ascii_upper(char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; }

// CON, PRN, AUX, NUL, COM1-9, LPT1-9 (any case), alone or before a '.'.
bool is_windows_device_name(std::string_view s) {
    const usize dot = s.find('.');
    const std::string_view stem = dot == std::string_view::npos ? s : s.substr(0, dot);
    char up[5] = {};
    if (stem.size() < 3 || stem.size() > 4) return false;
    for (usize i = 0; i < stem.size(); ++i) up[i] = ascii_upper(stem[i]);
    const std::string_view u(up, stem.size());
    if (u == "CON" || u == "PRN" || u == "AUX" || u == "NUL") return true;
    return u.size() == 4 && (u.substr(0, 3) == "COM" || u.substr(0, 3) == "LPT") && u[3] >= '1' && u[3] <= '9';
}

bool is_version(std::string_view s) {
    if (s.empty() || s.size() > 31 || !is_digit(s.front())) return false;
    for (const char c : s) {
        if (!is_alpha(c) && !is_digit(c) && c != '.' && c != '+' && c != '-') return false;
    }
    return true;
}

// Parses a decimal integer in [lo, hi] (no sign, no fraction, no exponent).
bool parse_uint(std::string_view s, u32 lo, u32 hi, u32* out) {
    if (s.empty() || s.size() > 9) return false;
    u32 v = 0;
    for (const char c : s) {
        if (!is_digit(c)) return false;
        v = v * 10u + static_cast<u32>(c - '0');
    }
    if (v < lo || v > hi) return false;
    *out = v;
    return true;
}

Error at(const char* source, u32 line, const char* what) {
    return make_error(ErrorCode::InvalidArgument, "%s:%u: %s", source, line, what);
}

Error at_key(const char* source, const GdfNode& node, const char* what) {
    return make_error(ErrorCode::InvalidArgument, "%s:%u: %.*s: %s", source, node.line,
                      static_cast<int>(node.key.size() > 40 ? 40 : node.key.size()), node.key.data(), what);
}

// A plain `key value` statement: exactly one value, no block, no list.
bool is_scalar(const GdfNode& n) { return n.value_count() == 1 && !n.has_block && !n.has_list; }

// `key value` statements of a block with integer values: `nav` and `budget`.
struct UintKey {
    std::string_view name;
    u32 lo;
    u32 hi;
};

// One `key value` statement of `keys` into `out` (the key's index into `seen`).
template <usize N>
Status parse_uint_key(const GdfNode& n, const char* source, const UintKey (&keys)[N], u32* const (&out)[N],
                      bool (&seen)[N]) {
    usize key = N;
    for (usize k = 0; k < N; ++k) {
        if (n.key == keys[k].name) key = k;
    }
    if (key == N) return at_key(source, n, "unknown key");
    if (seen[key]) return at_key(source, n, "repeated key");
    seen[key] = true;
    if (!is_scalar(n)) return at_key(source, n, "expects exactly one value");
    if (!parse_uint(n.value(0), keys[key].lo, keys[key].hi, out[key])) return at_key(source, n, "value out of range");
    return {};
}

template <usize N>
Status parse_uint_block(const GdfNode& block, const char* source, const UintKey (&keys)[N], u32* const (&out)[N]) {
    bool seen[N] = {};
    for (const GdfNode& n : block.children()) GRIM_TRY(parse_uint_key(n, source, keys, out, seen));
    return {};
}

Status parse_nav_block(const GdfNode& block, const char* source, ProjectNav& nav) {
    if (block.value_count() != 0 || !block.has_block || block.has_list) {
        return at_key(source, block, "expects 'nav { ... }'");
    }
    static constexpr UintKey kNavKeys[] = {
        {"agent_radius", 1, 512},   {"agent_height", 1, 1024}, {"agent_climb", 0, 256},
        {"agent_max_slope", 1, 89}, {"cell_size", 1, 64},      {"cell_height", 1, 64},
    };
    u32* const out[] = {&nav.agent_radius,    &nav.agent_height, &nav.agent_climb,
                        &nav.agent_max_slope, &nav.cell_size,    &nav.cell_height};
    GRIM_TRY(parse_uint_block(block, source, kNavKeys, out));
    if (nav.agent_climb >= nav.agent_height) return at_key(source, block, "agent_climb must be below agent_height");
    nav.enabled = true;
    return {};
}

// `base <id>`: the values of an earlier profile (not its maps).
Status parse_budget_base(const GdfNode& n, const char* source, const ProjectBudget* earlier, u32 earlier_count,
                         ProjectBudget& budget) {
    if (!is_scalar(n)) return at_key(source, n, "expects exactly one value");
    for (u32 i = 0; i < earlier_count; ++i) {
        if (earlier[i].id.view() != n.value(0)) continue;
        const FixedString<32> id = budget.id;
        budget = earlier[i];
        budget.id = id;
        budget.map_count = 0;
        return {};
    }
    return at_key(source, n, "names no earlier budget profile");
}

// `maps [ "a" "b" ]`: map names (no directory, no extension).
Status parse_budget_maps(const GdfNode& n, const char* source, ProjectBudget& budget) {
    if (n.value_count() != 0 || n.has_block || !n.has_list) return at_key(source, n, "expects 'maps [ ... ]'");
    for (const std::string_view map : n.list) {
        if (!project_is_map_name(map, FixedString<32>::capacity())) {
            return at_key(source, n, "expects map names ([A-Za-z0-9_-]+, 31 max)");
        }
        if (budget.map_count >= kMaxBudgetMaps) return at_key(source, n, "too many maps");
        budget.maps[budget.map_count++].assign(map);
    }
    return {};
}

Status parse_budget_block(const GdfNode& block, const char* source, const ProjectBudget* earlier, u32 earlier_count,
                          ProjectBudget& budget) {
    static constexpr UintKey kBudgetKeys[] = {
        {"map_memory_mb", 1, 65536},  {"lightmap_pages", 1, 4096},     {"entities", 1, 1000000},
        {"max_dark_percent", 0, 100}, {"light_floor_percent", 0, 100},
    };
    // The base first: the block's own values override it wherever `base` stands.
    for (const GdfNode& n : block.children()) {
        if (n.key == "base") GRIM_TRY(parse_budget_base(n, source, earlier, earlier_count, budget));
    }
    u32* const out[] = {&budget.map_memory_mb, &budget.lightmap_pages, &budget.entities, &budget.max_dark_percent,
                        &budget.light_floor_percent};
    bool seen[std::size(kBudgetKeys)] = {};
    bool seen_base = false;
    bool seen_maps = false;
    for (const GdfNode& n : block.children()) {
        if (n.key == "base" || n.key == "maps") {
            bool& seen_it = n.key == "base" ? seen_base : seen_maps;
            if (seen_it) return at_key(source, n, "repeated key");
            seen_it = true;
            if (n.key == "maps") GRIM_TRY(parse_budget_maps(n, source, budget));
            continue;
        }
        GRIM_TRY(parse_uint_key(n, source, kBudgetKeys, out, seen));
    }
    budget.defined = true;
    return {};
}

// A map listed by two profiles is an error: which limits apply would depend on the file order.
Status check_map_lists(const ProjectManifest& m, const char* source) {
    for (u32 a = 0; a < m.map_budget_count; ++a) {
        for (u32 i = 0; i < m.map_budgets[a].map_count; ++i) {
            const std::string_view map = m.map_budgets[a].maps[i].view();
            for (u32 b = a; b < m.map_budget_count; ++b) {
                for (u32 j = b == a ? i + 1 : 0; j < m.map_budgets[b].map_count; ++j) {
                    if (m.map_budgets[b].maps[j].view() != map) continue;
                    return make_error(ErrorCode::InvalidArgument, "%s: map '%s' is listed twice in budget profiles",
                                      source, m.map_budgets[a].maps[i].c_str());
                }
            }
        }
    }
    return {};
}

enum Key : u32 {
    kKeyName,
    kKeyVersion,
    kKeyEngineApi,
    kKeyContentVersion,
    kKeyUserDir,
    kKeyStartMap,
    kKeyTickRate,
    kKeyBudgetProfile,
    kKeyCount,
};

constexpr std::string_view kKeyNames[kKeyCount] = {
    "name", "version", "engine_api", "content_version", "user_dir", "start_map", "tick_rate", "budget_profile",
};

Status parse_project_block(const GdfNode& project, const char* source, ProjectManifest& m) {
    const GdfNode* seen[kKeyCount] = {};
    bool seen_nav = false;
    for (const GdfNode& n : project.children()) {
        if (n.key == "nav") {
            if (seen_nav) return at_key(source, n, "repeated key");
            seen_nav = true;
            GRIM_TRY(parse_nav_block(n, source, m.nav));
            continue;
        }
        u32 key = kKeyCount;
        for (u32 k = 0; k < kKeyCount; ++k) {
            if (n.key == kKeyNames[k]) key = k;
        }
        if (key == kKeyCount) return at_key(source, n, "unknown key");
        if (seen[key]) return at_key(source, n, "repeated key");
        seen[key] = &n;
        if (!is_scalar(n)) return at_key(source, n, "expects exactly one value");
        const std::string_view v = n.value(0);
        switch (key) {
            case kKeyName:
                if (!is_display_text(v, decltype(m.name)::capacity())) {
                    return at_key(source, n, "must be 1-63 printable bytes without leading or trailing spaces");
                }
                m.name.assign(v);
                break;
            case kKeyVersion:
                if (!is_version(v)) return at_key(source, n, "must start with a digit and use [0-9A-Za-z.+-] (31 max)");
                m.version.assign(v);
                break;
            case kKeyEngineApi:
                if (!parse_uint(v, 1, 1000000, &m.engine_api)) return at_key(source, n, "must be an integer >= 1");
                break;
            case kKeyContentVersion:
                if (!parse_uint(v, 1, 1000000000, &m.content_version)) {
                    return at_key(source, n, "must be an integer >= 1");
                }
                break;
            case kKeyUserDir:
                if (!project_is_path_segment(v, decltype(m.user_dir)::capacity())) {
                    return at_key(source, n, "must be one portable path segment (no / \\ : * ? \" < > |, not . or ..)");
                }
                m.user_dir.assign(v);
                break;
            case kKeyStartMap:
                if (!v.empty() && !project_is_map_name(v, decltype(m.start_map)::capacity())) {
                    return at_key(source, n, "must be empty or a map name of [A-Za-z0-9_-]");
                }
                m.start_map.assign(v);
                break;
            case kKeyTickRate:
                if (!parse_uint(v, 1, 1000, &m.tick_rate)) return at_key(source, n, "must be an integer in 1..1000");
                break;
            case kKeyBudgetProfile:
                if (!v.empty() && !project_is_identifier(v, decltype(m.budget_profile)::capacity())) {
                    return at_key(source, n, "must be empty or an identifier [a-z][a-z0-9_]*");
                }
                m.budget_profile.assign(v);
                break;
            default: break;
        }
    }
    if (!seen[kKeyName]) return at(source, project.line, "project: missing required key 'name'");
    if (!seen[kKeyVersion]) return at(source, project.line, "project: missing required key 'version'");
    if (!seen[kKeyEngineApi]) return at(source, project.line, "project: missing required key 'engine_api'");
    if (!seen[kKeyUserDir]) {
        if (!project_is_path_segment(m.name.view(), decltype(m.user_dir)::capacity())) {
            return at(source, project.line, "project: name is not a valid directory name; set user_dir");
        }
        m.user_dir = m.name.view();
    }
    return {};
}

// Checks every `budget <id> { ... }` block; keeps the one budget_profile names and those that list maps.
Status parse_budgets(const GdfNode& root, const char* source, u32 count, ProjectManifest& m) {
    ProjectBudget all[kMaxBudgetProfiles];
    u32 parsed = 0;
    for (const GdfNode& n : root.children()) {
        if (n.key != "budget") continue;
        if (n.value_count() != 1 || !n.has_block || n.has_list)
            return at_key(source, n, "expects 'budget <id> { ... }'");
        if (!project_is_identifier(n.value(0), decltype(m.budget_profile)::capacity())) {
            return at_key(source, n, "id must be [a-z][a-z0-9_]* (31 max)");
        }
        for (u32 i = 0; i < parsed; ++i) {
            if (all[i].id.view() == n.value(0)) return at_key(source, n, "repeated budget profile");
        }
        if (parsed >= kMaxBudgetProfiles) return at_key(source, n, "too many budget profiles");
        ProjectBudget& b = all[parsed];
        b.id.assign(n.value(0));
        GRIM_TRY(parse_budget_block(n, source, all, parsed, b));
        ++parsed;
        if (b.id.view() == m.budget_profile.view()) m.budget = b;
        if (b.map_count > 0) m.map_budgets[m.map_budget_count++] = b;
    }
    if (count > 0 && !m.budget_profile.empty() && !m.budget.defined) {
        return make_error(ErrorCode::InvalidArgument, "%s: budget_profile '%s' names no budget block", source,
                          m.budget_profile.c_str());
    }
    return check_map_lists(m, source);
}

}  // namespace

bool project_is_identifier(std::string_view s, usize max_length) {
    if (s.empty() || s.size() > max_length || !is_lower(s.front())) return false;
    for (const char c : s) {
        if (!is_lower(c) && !is_digit(c) && c != '_') return false;
    }
    return true;
}

bool project_is_path_segment(std::string_view s, usize max_length) {
    if (s.empty() || s.size() > max_length || s == "." || s == "..") return false;
    if (is_windows_device_name(s)) return false;
    // Windows also rejects trailing dots and spaces; leading spaces are confusing everywhere.
    if (s.back() == '.' || s.back() == ' ' || s.front() == ' ') return false;
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (c < 0x20 || c == 0x7F) return false;
        switch (ch) {
            case '/':
            case '\\':
            case ':':
            case '*':
            case '?':
            case '"':
            case '<':
            case '>':
            case '|': return false;
            default: break;
        }
    }
    return true;
}

bool project_is_map_name(std::string_view s, usize max_length) {
    if (s.empty() || s.size() > max_length) return false;
    for (const char c : s) {
        if (!is_alpha(c) && !is_digit(c) && c != '_' && c != '-') return false;
    }
    return true;
}

Result<ProjectManifest> project_manifest_parse(std::string_view text, const char* source_name) {
    const char* source = source_name ? source_name : kProjectManifestPath;
    GdfDocument doc(MemTag::Temp);
    GRIM_TRY(gdf_parse(text, source, doc));

    const GdfNode* version = nullptr;
    const GdfNode* project = nullptr;
    u32 budgets = 0;
    for (const GdfNode& n : doc.root().children()) {
        if (n.key == "manifest") {
            if (version) return at_key(source, n, "repeated key");
            version = &n;
        } else if (n.key == "project") {
            if (project) return at_key(source, n, "only one project per manifest");
            project = &n;
        } else if (n.key == "budget") {
            ++budgets;
        } else {
            return at_key(source, n, "unknown top-level key (expected 'manifest', 'project' or 'budget')");
        }
    }
    if (!version) return at(source, 1, "missing 'manifest <version>' line");
    u32 format = 0;
    if (!is_scalar(*version) || !parse_uint(version->value(0), 1, 1000000, &format)) {
        return at_key(source, *version, "expects one positive integer");
    }
    if (format > kProjectManifestVersion) {
        return make_error(ErrorCode::Unsupported, "%s:%u: manifest version %u is newer than this engine reads (%u)",
                          source, version->line, format, kProjectManifestVersion);
    }
    if (!project) return at(source, version->line, "missing 'project <id> { ... }' block");
    if (project->value_count() != 1 || !project->has_block || project->has_list) {
        return at_key(source, *project, "expects 'project <id> { ... }'");
    }
    ProjectManifest m;
    if (!project_is_identifier(project->value(0), decltype(m.id)::capacity())) {
        return at_key(source, *project, "id must be [a-z][a-z0-9_]* (31 max)");
    }
    m.id.assign(project->value(0));
    GRIM_TRY(parse_project_block(*project, source, m));
    GRIM_TRY(parse_budgets(doc.root(), source, budgets, m));
    return m;
}

const ProjectBudget& project_budget_for_map(const ProjectManifest& manifest, std::string_view map) {
    for (u32 b = 0; b < manifest.map_budget_count; ++b) {
        const ProjectBudget& budget = manifest.map_budgets[b];
        for (u32 i = 0; i < budget.map_count; ++i) {
            if (budget.maps[i].view() == map) return budget;
        }
    }
    return manifest.budget;
}

Status project_manifest_check_host(const ProjectManifest& manifest, const ProjectHost& host) {
    if (!host.expected_id.empty() && manifest.id.view() != host.expected_id) {
        return make_error(
            ErrorCode::Unsupported, "game.gdf is for project '%s', this program runs '%.*s'", manifest.id.c_str(),
            static_cast<int>(host.expected_id.size() > 32 ? 32 : host.expected_id.size()), host.expected_id.data());
    }
    if (manifest.engine_api < kEngineApiMinSupported || manifest.engine_api > kEngineApiVersion) {
        return make_error(ErrorCode::Unsupported, "project '%s' targets engine API %u; this engine supports %u..%u",
                          manifest.id.c_str(), manifest.engine_api, kEngineApiMinSupported, kEngineApiVersion);
    }
    if (host.tick_rate != 0 && manifest.tick_rate != host.tick_rate) {
        return make_error(ErrorCode::Unsupported, "project '%s' needs a %u Hz simulation; this program runs %u Hz",
                          manifest.id.c_str(), manifest.tick_rate, host.tick_rate);
    }
    return {};
}

ProjectManifest project_manifest_fallback(std::string_view id, std::string_view name) {
    ProjectManifest m;
    m.id.assign(id.empty() ? std::string_view("unnamed") : id);
    m.name.assign(name);
    m.version.assign("0");
    m.user_dir.assign(name);
    return m;
}

}  // namespace grim
