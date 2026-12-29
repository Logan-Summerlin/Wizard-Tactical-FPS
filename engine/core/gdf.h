// GDF: Grimoire Definition Format. Syntax
#pragma once

#include <span>
#include <string_view>

#include "engine/core/math_vec.h"
#include "engine/core/memory.h"
#include "engine/core/result.h"
#include "engine/core/types.h"

namespace grim {

struct GdfNode;

class GdfChildRange {
public:
    class Iterator {
    public:
        explicit Iterator(const GdfNode* node) : node_(node) {}
        const GdfNode& operator*() const { return *node_; }
        const GdfNode* operator->() const { return node_; }
        Iterator& operator++();
        bool operator!=(const Iterator& other) const { return node_ != other.node_; }
        bool operator==(const Iterator& other) const { return node_ == other.node_; }

    private:
        const GdfNode* node_;
    };

    explicit GdfChildRange(const GdfNode* first) : first_(first) {}
    Iterator begin() const { return Iterator(first_); }
    Iterator end() const { return Iterator(nullptr); }

private:
    const GdfNode* first_;
};

struct GdfNode {
    std::string_view key;
    std::span<const std::string_view> values;
    std::span<const std::string_view> list;  // items of '[ ... ]'
    GdfNode* first_child = nullptr;
    GdfNode* last_child = nullptr;
    GdfNode* next_sibling = nullptr;
    u32 child_count = 0;
    u32 line = 0;            // 1-based source line of the key
    bool has_block = false;  // had '{ ... }' (possibly empty)
    bool has_list = false;   // had '[ ... ]' (possibly empty)

    GdfChildRange children() const { return GdfChildRange(first_child); }
    // First child with `key`, or nullptr.
    const GdfNode* find(std::string_view child_key) const;
    // Next child after `after` (a child of this node) with `key`.
    bool has(std::string_view child_key) const { return find(child_key) != nullptr; }
    u32 count(std::string_view child_key) const;

    usize value_count() const { return values.size(); }
    std::string_view value(usize i, std::string_view fallback = {}) const {
        return i < values.size() ? values[i] : fallback;
    }
    f32 value_f32(usize i, f32 fallback) const;
    i32 value_i32(usize i, i32 fallback) const;
    bool value_bool(usize i, bool fallback) const;

    // Child statement accessors (first value of child `key`).
    std::string_view get_str(std::string_view child_key, std::string_view fallback = {}) const;
    f32 get_f32(std::string_view child_key, f32 fallback) const;
    i32 get_i32(std::string_view child_key, i32 fallback) const;
    // true/false/1/0/yes/no/on/off.
    bool get_bool(std::string_view child_key, bool fallback) const;
};

class GdfDocument {
public:
    explicit GdfDocument(MemTag tag = MemTag::Game);
    ~GdfDocument() = default;
    GdfDocument(const GdfDocument&) = delete;
    GdfDocument& operator=(const GdfDocument&) = delete;
    GdfDocument(GdfDocument&& other) noexcept;
    GdfDocument& operator=(GdfDocument&& other) noexcept;

    const GdfNode& root() const { return root_; }
    void clear();
    const char* source_name() const { return source_name_; }
    u32 node_count() const { return node_count_; }

private:
    friend class GdfParser;
    BlockArena arena_;
    GdfNode root_;
    u32 node_count_ = 0;
    char source_name_[128] = {};
};

// Parses `text`; on error the document is cleared and the Error message is
// "<source_name>:<line>: <what>".
Status gdf_parse(std::string_view text, const char* source_name, GdfDocument& out);

// Logs "<source_name>:<line>: <where>: unknown key '<key>'". Every loader calls it for a key it does not know: a typing
// mistake must not pass as a default value.
void gdf_warn_unknown_key(const char* source_name, const GdfNode& node, const char* where);

}  // namespace grim
