// Typed checks of definition files against an entity-schema-format schema (see defs_check.h).
#include "tools/defc/defs_check.h"

#include <string>

namespace defc {

namespace {

struct Checker {
    const grim::EntitySchema& schema;
    std::string_view source;
    std::ostream& diag;
    DefsCheckResult result;

    void report(bool error, grim::u32 line, const std::string& where, std::string_view key, std::string_view message) {
        diag << source << ':' << line << ": " << (error ? "error" : "warning") << ": " << where;
        if (!key.empty()) diag << ": " << key;
        diag << ": " << message << '\n';
        if (error) {
            ++result.errors;
        } else {
            ++result.warnings;
        }
    }

    // The class of block `key` inside `parent`: parent__key, else base__key over the parent's ancestors.
    const grim::SchemaClass* block_class(const grim::SchemaClass& parent, std::string_view key) const {
        const std::string own = std::string(parent.name) + "__" + std::string(key);
        if (const grim::SchemaClass* c = schema.find_class(own)) return c;
        for (const grim::u32 a : schema.ancestors(parent)) {
            const std::string inherited = std::string(schema.class_at(a).name) + "__" + std::string(key);
            if (const grim::SchemaClass* c = schema.find_class(inherited)) return c;
        }
        return nullptr;
    }

    void check_value(const grim::SchemaField& field, std::string_view value, grim::u32 line, const std::string& where) {
        char why[192] = {};
        bool out_of_range = false;
        if (!grim::entity_schema_check_value(schema, field, value, why, sizeof(why), &out_of_range)) {
            report(true, line, where, field.name, why);
        } else if (out_of_range) {
            report(false, line, where, field.name, why);
        }
    }

    void check_statement(const grim::SchemaClass& cls, const grim::GdfNode& node, const std::string& where) {
        const grim::SchemaField* field = schema.find_field(cls, node.key);
        if (!field) {
            report(true, node.line, where, node.key, "unknown key");
            return;
        }
        if (node.values.empty() && !node.has_list) {
            report(true, node.line, where, node.key, "no value");
            return;
        }
        for (const std::string_view v : node.values) check_value(*field, v, node.line, where);
        for (const std::string_view v : node.list) check_value(*field, v, node.line, where);
    }

    void check_block(const grim::SchemaClass& cls, const grim::GdfNode& block, const std::string& where) {
        for (const grim::GdfNode& child : block.children()) {
            if (child.has_block) {
                const grim::SchemaClass* sub = block_class(cls, child.key);
                if (!sub) {
                    report(true, child.line, where, child.key, "unknown block");
                    continue;
                }
                check_block(*sub, child, where + ": " + std::string(child.key));
            } else {
                check_statement(cls, child, where);
            }
        }
        schema.for_each_field(cls, [&](const grim::SchemaField& f) {
            if (f.required && !block.has(f.name)) report(true, block.line, where, f.name, "required key missing");
        });
    }
};

}  // namespace

DefsCheckResult defs_check(const grim::EntitySchema& schema, const grim::GdfDocument& doc, std::string_view source,
                           std::ostream& diag) {
    Checker c{schema, source, diag, {}};
    for (const grim::GdfNode& node : doc.root().children()) {
        const std::string where = std::string(node.key) + " " + std::string(node.value(0));
        const grim::SchemaClass* cls = schema.find_class(node.key);
        // Nested block classes ("item__resource") and bases are not statements of their own.
        if (!cls || cls->kind == grim::SchemaClassKind::Base || node.key.find("__") != std::string_view::npos) {
            c.report(true, node.line, where, {}, "unknown statement");
            continue;
        }
        ++c.result.statements;
        if (!node.has_block) {
            c.report(true, node.line, where, {}, "expected a block { ... }");
            continue;
        }
        c.check_block(*cls, node, where);
    }
    return c.result;
}

}  // namespace defc
