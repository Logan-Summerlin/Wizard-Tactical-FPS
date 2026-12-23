// Fuzz target: the GDF parser (engine/core/gdf.h). Input: GDF text.
#include "engine/core/gdf.h"

#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

// Checks the links of a node's children and every accessor on them; returns the number of nodes below it.
u32 walk(const GdfNode& node, u32* last_line, int depth) {
    check(depth <= 70);  // the parser limits nesting to 64
    u32 children = 0;
    u32 nodes = 0;
    const GdfNode* last = nullptr;
    for (const GdfNode& child : node.children()) {
        ++children;
        last = &child;
        check(!child.key.empty());
        check(child.line >= 1 && child.line >= *last_line);  // document order
        *last_line = child.line;
        check(child.has_list || child.list.empty());
        check(child.has_block || child.first_child == nullptr);

        const GdfNode* found = node.find(child.key);
        check(found != nullptr && node.count(child.key) >= 1);
        for (usize i = 0; i <= child.value_count(); ++i) {
            consume(child.value_f32(i, 1.5f));
            consume(child.value_i32(i, 7));
            consume(child.value_bool(i, true));
            consume(child.value(i, "x").size());
        }
        consume(node.get_str(child.key).size());
        consume(node.get_f32(child.key, 0.0f));
        consume(node.get_i32(child.key, 0));
        consume(node.get_bool(child.key, false));
        for (const std::string_view item : child.list) consume(item.size());
        nodes += 1 + walk(child, last_line, depth + 1);
    }
    check(children == node.child_count && last == node.last_child);
    return nodes;
}

void check_document(const GdfDocument& doc) {
    u32 last_line = 0;
    check(walk(doc.root(), &last_line, 0) == doc.node_count());
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    GdfDocument doc(MemTag::Temp);
    if (!gdf_parse(as_text(data, size), "fuzz.gdf", doc)) {
        check(doc.root().first_child == nullptr && doc.node_count() == 0);  // errors leave an empty document
        return 0;
    }
    check_document(doc);
    GdfDocument moved(std::move(doc));  // hands the arena over: every view stays valid
    GdfDocument assigned(MemTag::Temp);
    assigned = std::move(moved);
    check_document(assigned);
    return 0;
}
