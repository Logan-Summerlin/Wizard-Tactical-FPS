// defc commands: manifest and schema checks, FGD and entity catalogue generation (see defc.h).
#include "tools/defc/defc.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string_view>
#include <vector>

#include "engine/core/project.h"
#include "engine/core/string_util.h"
#include "tools/defc/defs_check.h"

namespace defc {

namespace {

namespace fs = std::filesystem;

std::string str(std::string_view v) { return std::string(v); }

bool is_integer(std::string_view v) {
    grim::i32 x = 0;
    return grim::parse_i32(v, &x);
}

bool read_file(const std::string& path, std::string* out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out->assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool write_file(const std::string& path, const std::string& text) {
    std::error_code ec;
    const fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << text;
    return static_cast<bool>(out);
}

// ---- FGD ----------------------------------------------------------------------------------

std::string fgd_value(const grim::SchemaField& f, std::string_view v) {
    const bool raw =
        f.type == grim::SchemaFieldType::Integer || (f.type == grim::SchemaFieldType::Choices && is_integer(v));
    return raw ? str(v) : "\"" + str(v) + "\"";
}

void fgd_field(std::ostringstream& o, const grim::EntitySchema& s, const grim::SchemaField& f) {
    o << '\t' << f.name << '(' << grim::schema_field_type_name(f.type) << ") : \"" << f.label << '"';
    if (f.has_default || !f.help.empty()) {
        o << " :";
        if (f.has_default) o << ' ' << fgd_value(f, f.default_value);
        if (!f.help.empty()) o << " : \"" << f.help << '"';
    }
    if (f.type == grim::SchemaFieldType::Choices) {
        o << " =\n\t[\n";
        for (const grim::SchemaChoice& c : s.choices(f)) {
            o << "\t\t" << (is_integer(c.value) ? str(c.value) : "\"" + str(c.value) + "\"") << " : \"" << c.label
              << "\"\n";
        }
        o << "\t]";
    }
    o << '\n';
}

void fgd_section(std::ostringstream& o, std::string_view title) {
    o << "// ---------------------------------------------------------------------------\n"
      << "// " << title << '\n'
      << "// ---------------------------------------------------------------------------\n\n";
}

// ---- Catalogue ------------------------------------------------------------------------------

// Text for a Markdown table cell.
std::string cell(std::string_view v) {
    std::string out;
    for (const char c : v) {
        if (c == '|') {
            out += "\\|";
        } else {
            out += c;
        }
    }
    return out;
}

std::string code(std::string_view v) { return v.empty() ? std::string("`\"\"`") : "`" + cell(v) + "`"; }

std::string fmt_number(double v) {
    if (v == std::floor(v) && std::fabs(v) < 1e15) return std::to_string(static_cast<long long>(v));
    std::ostringstream o;
    o << v;
    return o.str();
}

std::string kind_name(grim::SchemaClassKind k) {
    switch (k) {
        case grim::SchemaClassKind::Base: return "base";
        case grim::SchemaClassKind::Point: return "point";
        case grim::SchemaClassKind::Solid: return "solid";
    }
    return "?";
}

// Name of the class (cls or one of its bases) whose own fields hold `f`.
std::string_view owner_of(const grim::EntitySchema& s, const grim::SchemaClass& cls, const grim::SchemaField* f) {
    for (const grim::SchemaField& own : s.fields(cls)) {
        if (&own == f) return cls.name;
    }
    for (const grim::u32 a : s.ancestors(cls)) {
        for (const grim::SchemaField& own : s.fields(s.class_at(a))) {
            if (&own == f) return s.class_at(a).name;
        }
    }
    return {};
}

void own_flag_rows(std::ostringstream& o, const grim::EntitySchema& s, const grim::SchemaClass& cls) {
    for (const grim::SchemaFlag& fl : s.flags(cls)) {
        o << "| " << fl.bit << " | " << cell(fl.label) << " | " << (fl.on ? "on" : "off") << " | " << cell(cls.name)
          << " |\n";
    }
}

void flag_rows(std::ostringstream& o, const grim::EntitySchema& s, const grim::SchemaClass& cls) {
    own_flag_rows(o, s, cls);
    for (const grim::u32 a : s.ancestors(cls)) own_flag_rows(o, s, s.class_at(a));
}

// ---- Commands ---------------------------------------------------------------------------------

struct Args {
    std::vector<std::string> positional;
    std::string out_path;
    std::string id;
    std::string content;  // defs: content directory for the asset reference checks
    bool check = false;
    bool werror = false;
};

bool parse_args(int argc, const char* const* argv, int first, Args* a, std::ostream& err) {
    for (int i = first; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "-o" && i + 1 < argc) {
            a->out_path = argv[++i];
        } else if (arg == "--id" && i + 1 < argc) {
            a->id = argv[++i];
        } else if (arg == "--content" && i + 1 < argc) {
            a->content = argv[++i];
        } else if (arg == "--check") {
            a->check = true;
        } else if (arg == "--werror") {
            a->werror = true;
        } else if (!arg.empty() && arg[0] == '-') {
            err << "defc: unknown option " << arg << "\n";
            return false;
        } else {
            a->positional.emplace_back(arg);
        }
    }
    return true;
}

void usage(std::ostream& err) {
    err << "usage:\n"
           "  defc check <entities.gdf>\n"
           "  defc fgd <entities.gdf> -o <out.fgd> [--check]\n"
           "  defc catalogue <entities.gdf> -o <out.md> [--check]\n"
           "  defc manifest <game.gdf> [--id <project>]\n"
           "  defc defs <defschema.gdf> <definitions.gdf>... [--werror] [--content <dir>]\n";
}

bool load_schema(const std::string& path, grim::EntitySchema& schema, std::ostream& err) {
    std::string text;
    if (!read_file(path, &text)) {
        err << path << ": cannot read\n";
        return false;
    }
    if (grim::Status st = schema.parse(text, path.c_str()); !st) {
        err << st.error().message << "\n";
        return false;
    }
    return true;
}

// Writes `text` to `path`, or with --check compares it.
int emit(const std::string& path, const std::string& text, bool check, const char* what, std::ostream& out,
         std::ostream& err) {
    if (check) {
        std::string existing;
        if (!read_file(path, &existing)) {
            err << "stale: " << path << " is missing (" << what << ")\n";
            return kExitError;
        }
        // A Windows checkout may have CRLF line ends (core.autocrlf): compare
        // the text, not the line-end convention.
        std::erase(existing, '\r');
        if (existing != text) {
            err << "stale: " << path << " differs from the " << what
                << " generated from the schema; run `python3 tools/dev.py validate --fix`\n";
            return kExitError;
        }
        out << path << ": up to date\n";
        return kExitOk;
    }
    if (!write_file(path, text)) {
        err << path << ": cannot write\n";
        return kExitError;
    }
    out << "wrote " << path << "\n";
    return kExitOk;
}

}  // namespace

std::string fgd_text(const grim::EntitySchema& s, const std::string& source) {
    std::ostringstream o;
    for (const std::string_view note : s.notes()) {
        if (note.empty()) {
            o << "//\n";
        } else {
            o << "// " << note << '\n';
        }
    }
    o << "//\n"
      << "// GENERATED from " << source << " by `defc fgd`: edit the schema, not this\n"
      << "// file (`python3 tools/dev.py validate --fix` regenerates it).\n\n";
    std::string_view pending_section;
    bool first = true;
    for (const grim::SchemaClass& c : s.classes()) {
        if (!c.section.empty()) pending_section = c.section;
        if (c.hidden) continue;
        if (!first) o << '\n';
        first = false;
        if (!pending_section.empty()) {
            fgd_section(o, pending_section);
            pending_section = {};
        }
        o << '@' << grim::schema_class_kind_fgd(c.kind);
        if (c.base_count) {
            o << " base(";
            bool sep = false;
            for (const grim::u32 b : s.bases(c)) {
                o << (sep ? ", " : "") << s.class_at(b).name;
                sep = true;
            }
            o << ')';
        }
        if (c.has_size) {
            o << " size(" << c.size[0] << ' ' << c.size[1] << ' ' << c.size[2] << ", " << c.size[3] << ' ' << c.size[4]
              << ' ' << c.size[5] << ')';
        }
        if (c.has_color) o << " color(" << c.color[0] << ' ' << c.color[1] << ' ' << c.color[2] << ')';
        if (!c.editor_model.empty()) o << " model(" << c.editor_model << ')';
        o << " = " << c.name;
        if (!c.help.empty()) o << " : \"" << c.help << '"';
        bool any_field = false;
        for (const grim::SchemaField& f : s.fields(c)) any_field = any_field || !f.hidden;
        if (!any_field && c.flag_count == 0) {
            o << " []\n";
            continue;
        }
        o << "\n[\n";
        for (const grim::SchemaField& f : s.fields(c)) {
            if (!f.hidden) fgd_field(o, s, f);
        }
        if (c.flag_count) {
            o << "\tspawnflags(flags) =\n\t[\n";
            for (const grim::SchemaFlag& fl : s.flags(c)) {
                o << "\t\t" << fl.bit << " : \"" << fl.label << "\" : " << (fl.on ? 1 : 0) << '\n';
            }
            o << "\t]\n";
        }
        o << "]\n";
    }
    return o.str();
}

std::string catalogue_text(const grim::EntitySchema& s, const std::string& source) {
    std::ostringstream o;
    o << "# Entity catalogue\n\n"
      << "<!-- GENERATED from " << source << " by `defc catalogue`; do not edit.\n"
      << "     `python3 tools/dev.py validate --fix` regenerates it. -->\n\n"
      << "Every map entity class of the project, generated from the entity schema\n"
      << "([" << source << "](../../" << source << "); format and rules in\n"
      << "[entity-schema.md](entity-schema.md)). Inherited keys are listed with the\n"
      << "base that declares them. *Hidden* classes and keys are valid in maps but\n"
      << "not offered by the editor. Every entity may also carry `classname`,\n"
      << "`origin` (point classes), `model` (solid classes, `*N` after compilation)\n"
      << "and TrenchBroom's `_tb_*` keys.\n\n";

    o << "| Class | Kind | Description |\n|---|---|---|\n";
    for (const grim::SchemaClass& c : s.classes()) {
        if (c.kind == grim::SchemaClassKind::Base) continue;
        o << "| [`" << c.name << "`](#" << c.name << ") | " << kind_name(c.kind) << (c.hidden ? ", hidden" : "")
          << " | " << cell(c.help) << " |\n";
    }
    for (const grim::SchemaClass& c : s.classes()) {
        if (!c.section.empty()) o << "\n## " << c.section << "\n";
        if (c.kind == grim::SchemaClassKind::Base) continue;
        o << "\n### " << c.name << "\n\n";
        if (!c.help.empty()) o << c.help << "\n\n";
        o << "Kind: " << kind_name(c.kind) << (c.hidden ? " (hidden)" : "");
        if (c.base_count) {
            o << " · bases:";
            bool sep = false;
            for (const grim::u32 b : s.bases(c)) {
                o << (sep ? "," : "") << " `" << s.class_at(b).name << '`';
                sep = true;
            }
        }
        if (c.has_size) {
            o << " · editor box: " << c.size[0] << ' ' << c.size[1] << ' ' << c.size[2] << " to " << c.size[3] << ' '
              << c.size[4] << ' ' << c.size[5];
        }
        o << "\n";
        std::ostringstream rows;
        s.for_each_field(c, [&](const grim::SchemaField& f) {
            std::string range;
            if (f.has_min || f.has_max) {
                range = (f.has_min ? fmt_number(f.min) : "") + " .. " + (f.has_max ? fmt_number(f.max) : "");
            }
            if (f.type == grim::SchemaFieldType::Choices) {
                for (const grim::SchemaChoice& ch : s.choices(f)) {
                    if (!range.empty()) range += "<br>";
                    range += code(ch.value) + " " + cell(ch.label);
                }
            }
            std::string desc = cell(f.label);
            if (!f.help.empty()) desc += ": " + cell(f.help);
            std::string notes;
            if (f.required) notes += "required";
            if (f.hidden) notes += notes.empty() ? "hidden" : ", hidden";
            const std::string_view owner = owner_of(s, c, &f);
            if (owner != c.name) notes += (notes.empty() ? "from " : ", from ") + str(owner);
            rows << "| `" << f.name << "` | " << grim::schema_field_type_name(f.type) << " | "
                 << (f.has_default ? code(f.default_value) : std::string()) << " | " << range << " | " << desc << " | "
                 << notes << " |\n";
        });
        const std::string field_rows = rows.str();
        if (!field_rows.empty()) {
            o << "\n| Key | Type | Default | Range / choices | Meaning | Notes |\n|---|---|---|---|---|---|\n"
              << field_rows;
        }
        std::ostringstream flags;
        flag_rows(flags, s, c);
        if (!flags.str().empty()) {
            o << "\n| `spawnflags` bit | Meaning | Editor default | Declared by |\n|---|---|---|---|\n" << flags.str();
        }
    }
    return o.str();
}

namespace {

// defc defs: every definition file against the typed schema (defs_check.h).
int run_defs(const Args& a, std::ostream& out, std::ostream& err) {
    if (a.positional.size() < 2 || a.check || !a.out_path.empty()) {
        usage(err);
        return kExitUsage;
    }
    grim::EntitySchema schema(grim::MemTag::Temp);
    if (!load_schema(a.positional[0], schema, err)) return kExitError;
    std::unique_ptr<AssetIndex> assets;
    if (!a.content.empty()) assets = std::make_unique<AssetIndex>(a.content);
    bool failed = false;
    for (size_t i = 1; i < a.positional.size(); ++i) {
        const std::string& path = a.positional[i];
        std::string text;
        if (!read_file(path, &text)) {
            err << path << ": cannot read\n";
            failed = true;
            continue;
        }
        grim::GdfDocument doc;
        if (grim::Status st = grim::gdf_parse(text, path.c_str(), doc); !st) {
            err << st.error().message << "\n";
            failed = true;
            continue;
        }
        const DefsCheckResult r = defs_check(schema, doc, path, err, assets.get());
        failed = failed || r.errors > 0 || (a.werror && r.warnings > 0);
        out << path << ": " << r.statements << " statements, " << r.errors << " errors, " << r.warnings << " warnings";
        if (assets) out << ", " << r.references << " asset references";
        out << "\n";
    }
    return failed ? kExitError : kExitOk;
}

}  // namespace

int run(int argc, const char* const* argv, std::ostream& out, std::ostream& err) {
    if (argc < 2) {
        usage(err);
        return kExitUsage;
    }
    const std::string cmd = argv[1];
    Args a;
    if (!parse_args(argc, argv, 2, &a, err)) {
        usage(err);
        return kExitUsage;
    }
    if (cmd == "check" || cmd == "fgd" || cmd == "catalogue") {
        if (a.positional.size() != 1 || (cmd != "check" && a.out_path.empty())) {
            usage(err);
            return kExitUsage;
        }
        grim::EntitySchema schema(grim::MemTag::Temp);
        if (!load_schema(a.positional[0], schema, err)) return kExitError;
        if (cmd == "check") {
            size_t classes = 0;
            size_t hidden = 0;
            size_t bases = 0;
            for (const grim::SchemaClass& c : schema.classes()) {
                bases += c.kind == grim::SchemaClassKind::Base ? 1 : 0;
                classes += c.kind == grim::SchemaClassKind::Base ? 0 : 1;
                hidden += c.hidden ? 1 : 0;
            }
            out << a.positional[0] << ": OK (" << classes << " classes, " << hidden << " hidden, " << bases
                << " bases)\n";
            return kExitOk;
        }
        if (cmd == "fgd") return emit(a.out_path, fgd_text(schema, a.positional[0]), a.check, "FGD", out, err);
        return emit(a.out_path, catalogue_text(schema, a.positional[0]), a.check, "catalogue", out, err);
    }
    if (cmd == "defs") return run_defs(a, out, err);
    if (cmd == "manifest") {
        if (a.positional.size() != 1 || a.check || !a.out_path.empty()) {
            usage(err);
            return kExitUsage;
        }
        std::string text;
        if (!read_file(a.positional[0], &text)) {
            err << a.positional[0] << ": cannot read\n";
            return kExitError;
        }
        const grim::Result<grim::ProjectManifest> m = grim::project_manifest_parse(text, a.positional[0].c_str());
        if (!m) {
            err << m.error().message << "\n";
            return kExitError;
        }
        grim::ProjectHost host;
        host.expected_id = a.id;
        host.tick_rate = m->tick_rate;  // the host check here is about id and API; the rate is a host property
        if (grim::Status st = grim::project_manifest_check_host(*m, host); !st) {
            err << a.positional[0] << ": " << st.error().message << "\n";
            return kExitError;
        }
        out << a.positional[0] << ": OK (project " << m->id.c_str() << ", \"" << m->name.c_str() << "\" "
            << m->version.c_str() << ", engine API " << m->engine_api << ", " << m->tick_rate << " Hz)\n";
        return kExitOk;
    }
    err << "defc: unknown command " << cmd << "\n";
    usage(err);
    return kExitUsage;
}

}  // namespace defc
