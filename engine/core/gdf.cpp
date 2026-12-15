// GDF parser (see gdf.h for the syntax, including the single-line block rule).
#include "engine/core/gdf.h"

#include <cstring>

#include "engine/core/array.h"
#include "engine/core/string_util.h"

namespace grim {

namespace {
constexpr u32 kMaxDepth = 64;
constexpr usize kMaxItemsPerStatement = 65536;
constexpr usize kArenaBlockSize = 16 * kKiB;
}  // namespace

// ---------------------------------------------------------------------------
// GdfNode accessors
// ---------------------------------------------------------------------------

GdfChildRange::Iterator& GdfChildRange::Iterator::operator++() {
    node_ = node_->next_sibling;
    return *this;
}

const GdfNode* GdfNode::find(std::string_view child_key) const {
    for (const GdfNode* c = first_child; c; c = c->next_sibling) {
        if (c->key == child_key) return c;
    }
    return nullptr;
}

const GdfNode* GdfNode::find_next(const GdfNode* after, std::string_view child_key) const {
    for (const GdfNode* c = after ? after->next_sibling : first_child; c; c = c->next_sibling) {
        if (c->key == child_key) return c;
    }
    return nullptr;
}

u32 GdfNode::count(std::string_view child_key) const {
    u32 n = 0;
    for (const GdfNode* c = first_child; c; c = c->next_sibling) {
        if (c->key == child_key) ++n;
    }
    return n;
}

f32 GdfNode::value_f32(usize i, f32 fallback) const {
    f32 v = 0.0f;
    return (i < values.size() && parse_f32(values[i], &v)) ? v : fallback;
}

i32 GdfNode::value_i32(usize i, i32 fallback) const {
    i32 v = 0;
    return (i < values.size() && parse_i32(values[i], &v)) ? v : fallback;
}

bool GdfNode::value_bool(usize i, bool fallback) const {
    bool v = false;
    return (i < values.size() && parse_bool(values[i], &v)) ? v : fallback;
}

std::string_view GdfNode::get_str(std::string_view child_key, std::string_view fallback) const {
    const GdfNode* c = find(child_key);
    return (c && !c->values.empty()) ? c->values[0] : fallback;
}

f32 GdfNode::get_f32(std::string_view child_key, f32 fallback) const {
    const GdfNode* c = find(child_key);
    return c ? c->value_f32(0, fallback) : fallback;
}

i32 GdfNode::get_i32(std::string_view child_key, i32 fallback) const {
    const GdfNode* c = find(child_key);
    return c ? c->value_i32(0, fallback) : fallback;
}

bool GdfNode::get_bool(std::string_view child_key, bool fallback) const {
    const GdfNode* c = find(child_key);
    return c ? c->value_bool(0, fallback) : fallback;
}

Vec3 GdfNode::get_vec3(std::string_view child_key, Vec3 fallback) const {
    const GdfNode* c = find(child_key);
    if (!c || c->values.size() < 3) return fallback;
    Vec3 v;
    if (!parse_f32(c->values[0], &v.x) || !parse_f32(c->values[1], &v.y) || !parse_f32(c->values[2], &v.z))
        return fallback;
    return v;
}

// ---------------------------------------------------------------------------
// GdfDocument
// ---------------------------------------------------------------------------

GdfDocument::GdfDocument(MemTag tag) { arena_.init(kArenaBlockSize, tag); }

GdfDocument::GdfDocument(GdfDocument&& other) noexcept
    : arena_(std::move(other.arena_)), root_(other.root_), node_count_(other.node_count_) {
    std::memcpy(source_name_, other.source_name_, sizeof(source_name_));
    other.root_ = GdfNode{};
    other.node_count_ = 0;
    other.source_name_[0] = '\0';
}

GdfDocument& GdfDocument::operator=(GdfDocument&& other) noexcept {
    if (this != &other) {
        arena_ = std::move(other.arena_);
        root_ = other.root_;
        node_count_ = other.node_count_;
        std::memcpy(source_name_, other.source_name_, sizeof(source_name_));
        other.root_ = GdfNode{};
        other.node_count_ = 0;
        other.source_name_[0] = '\0';
    }
    return *this;
}

void GdfDocument::clear() {
    arena_.reset();
    root_ = GdfNode{};
    node_count_ = 0;
    source_name_[0] = '\0';
}

// ---------------------------------------------------------------------------
// Parser
// ---------------------------------------------------------------------------

class GdfParser {
public:
    GdfParser(std::string_view text, const char* source_name, GdfDocument& doc)
        : tokens_(text, make_config()),
          doc_(doc),
          source_(source_name ? source_name : "<gdf>"),
          values_(MemTag::Temp),
          items_(MemTag::Temp) {}

    Status parse() {
        doc_.clear();
        str_copy(doc_.source_name_, sizeof(doc_.source_name_), source_);
        if (!parse_block(&doc_.root_, 0, 0)) {
            if (tokens_.has_error()) fail(tokens_.error_line(), tokens_.error());
            Status status = error_;
            doc_.clear();
            return status;
        }
        return {};
    }

private:
    static TokenizerConfig make_config() {
        TokenizerConfig config;
        config.punctuation = "{}[]";
        config.comments = true;
        config.quote_escapes = true;
        return config;
    }

    // Records the first error only.
    bool fail(u32 line, const char* what) {
        if (failed_) return false;
        failed_ = true;
        error_ = make_error(ErrorCode::Corrupt, "%s:%u: %s", source_, line, what);
        return false;
    }

    std::string_view store(const Token& token) {
        usize length = token.text.size();
        char* text = static_cast<char*>(doc_.arena_.alloc(length + 1, 1));
        if (token.has_escapes) {
            length = token_unescape(token.text, text, length + 1);
        } else {
            if (length) std::memcpy(text, token.text.data(), length);
            text[length] = '\0';
        }
        return std::string_view(text, length);
    }

    std::span<const std::string_view> finalize(Array<std::string_view>& scratch) {
        if (scratch.empty()) return {};
        auto* out = static_cast<std::string_view*>(
            doc_.arena_.alloc(sizeof(std::string_view) * scratch.size(), alignof(std::string_view)));
        for (usize i = 0; i < scratch.size(); ++i) new (out + i) std::string_view(scratch[i]);
        const std::span<const std::string_view> result(out, scratch.size());
        scratch.clear();
        return result;
    }

    GdfNode* add_node(GdfNode* parent, const Token& key) {
        GdfNode* node = doc_.arena_.make<GdfNode>();
        node->key = store(key);
        node->line = key.line;
        if (parent->last_child) {
            parent->last_child->next_sibling = node;
        } else {
            parent->first_child = node;
        }
        parent->last_child = node;
        ++parent->child_count;
        ++doc_.node_count_;
        return node;
    }

    // Parses statements into `parent` until the matching '}' (depth > 0) or
    // the end of input (depth 0). `open_line` is the line of the '{'.
    bool parse_block(GdfNode* parent, u32 depth, u32 open_line) {
        if (depth > kMaxDepth) {
            char message[64];
            str_format(message, sizeof(message), "blocks nested deeper than %u", kMaxDepth);
            return fail(open_line, message);
        }
        bool line_open = depth > 0;  // still on the line of this block's '{'
        GdfNode* previous = nullptr;
        for (;;) {
            Token t;
            if (!tokens_.peek(&t)) {
                if (tokens_.has_error()) return false;
                if (depth > 0) {
                    char message[64];
                    str_format(message, sizeof(message), "unterminated block (opened at line %u)", open_line);
                    return fail(open_line, message);
                }
                return true;
            }
            if (t.newline_before) line_open = false;
            if (t.is_punct('}')) {
                if (depth == 0) return fail(t.line, "unexpected '}'");
                tokens_.next(nullptr);
                return true;
            }
            if (t.is_punct('{')) {
                // Allman style: a '{' opening the next line belongs to the
                // preceding statement.
                if (t.newline_before && previous && !previous->has_block) {
                    tokens_.next(nullptr);
                    previous->has_block = true;
                    if (!parse_block(previous, depth + 1, t.line)) return false;
                    continue;
                }
                return fail(t.line, "unexpected '{' (a block must follow a key)");
            }
            if (t.punctuation)
                return fail(t.line, t.is_punct('[') ? "unexpected '[' (a list must follow a key)" : "unexpected ']'");
            if (t.quoted) return fail(t.line, "expected a key, found a quoted string");

            tokens_.next(nullptr);
            GdfNode* node = add_node(parent, t);
            previous = node;
            if (!parse_statement(node, depth, line_open)) return false;
        }
    }

    // Reads the values, list and optional block of one statement.
    bool parse_statement(GdfNode* node, u32 depth, bool inline_statement) {
        bool first = true;
        for (;;) {
            Token v;
            if (!tokens_.peek(&v)) {
                if (tokens_.has_error()) return false;
                break;
            }
            if (v.newline_before || v.is_punct('}')) break;
            if (v.is_punct(']')) return fail(v.line, "unexpected ']'");
            if (v.is_punct('[')) {
                tokens_.next(nullptr);
                if (!parse_list(node, v.line)) return false;
                first = false;
                continue;
            }
            if (v.is_punct('{')) {
                tokens_.next(nullptr);
                node->values = finalize(values_);
                node->has_block = true;
                return parse_block(node, depth + 1, v.line);
            }
            // Single-line block rule: an identifier-like token after the
            // first value starts the next statement.
            if (inline_statement && !first && !v.quoted && !v.text.empty() && is_ident_start(v.text[0])) break;
            tokens_.next(nullptr);
            if (values_.size() >= kMaxItemsPerStatement) return fail(v.line, "too many values in one statement");
            values_.push_back(store(v));
            first = false;
        }
        node->values = finalize(values_);
        return true;
    }

    bool parse_list(GdfNode* node, u32 open_line) {
        if (node->has_list) return fail(open_line, "a statement may have only one '[ ... ]' list");
        node->has_list = true;
        for (;;) {
            Token item;
            if (!tokens_.next(&item)) {
                if (tokens_.has_error()) return false;
                char message[64];
                str_format(message, sizeof(message), "unterminated list (opened at line %u)", open_line);
                return fail(open_line, message);
            }
            if (item.is_punct(']')) break;
            if (item.punctuation) {
                char message[48];
                str_format(message, sizeof(message), "unexpected '%c' inside a list", item.text[0]);
                return fail(item.line, message);
            }
            if (items_.size() >= kMaxItemsPerStatement) return fail(item.line, "too many items in one list");
            items_.push_back(store(item));
        }
        node->list = finalize(items_);
        return true;
    }

    Tokenizer tokens_;
    GdfDocument& doc_;
    const char* source_;
    Array<std::string_view> values_;
    Array<std::string_view> items_;
    Error error_;
    bool failed_ = false;
};

Status gdf_parse(std::string_view text, const char* source_name, GdfDocument& out) {
    GdfParser parser(text, source_name, out);
    return parser.parse();
}

}  // namespace grim
