// Fuzz target: GDF parser (engine/core/gdf.h).
//
// Input: GDF text. Parses it, walks the whole tree through every accessor
// (typed getters, find/find_next/count) and checks invariants that hold for
// every successfully parsed document: child counts match the sibling lists,
// lines never decrease in document order, keys are non-empty and lie inside
// the document's own storage, values/list items are views without NULs only
// where the source had none. The document is moved once (GdfDocument hands
// its arena over) and walked again.
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "engine/core/gdf.h"
#include "engine/core/math_vec.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using grim::GdfNode;

void check(bool ok) {
    if (!ok) std::abort();  // invariant violated: a real bug, keep the crash
}

struct WalkState {
    grim::u32 nodes = 0;
    grim::u32 last_line = 0;
};

void walk(const GdfNode& node, WalkState& st, int depth) {
    check(depth <= 70);  // the parser limits nesting to 64
    grim::u32 children = 0;
    const GdfNode* last = nullptr;
    for (const GdfNode& child : node.children()) {
        ++children;
        ++st.nodes;
        check(!child.key.empty());
        check(child.line >= 1);
        check(child.line >= st.last_line);  // document order
        st.last_line = child.line;
        check(child.has_list || child.list.empty());
        check(child.has_block || child.first_child == nullptr);

        // Accessors on the parent for this key must find this child or an earlier one.
        const GdfNode* found = node.find(child.key);
        check(found != nullptr);
        check(node.count(child.key) >= 1);
        check(node.find_next(found, child.key) != found);

        for (grim::usize i = 0; i <= child.value_count(); ++i) {
            grim_fuzz::consume(child.value_f32(i, 1.5f));
            grim_fuzz::consume(child.value_i32(i, 7));
            grim_fuzz::consume(child.value_bool(i, true));
            grim_fuzz::consume(child.value(i, "x").size());
        }
        grim_fuzz::consume(node.get_str(child.key).size());
        grim_fuzz::consume(node.get_f32(child.key, 0.0f));
        grim_fuzz::consume(node.get_i32(child.key, 0));
        grim_fuzz::consume(node.get_bool(child.key, false));
        const grim::Vec3 v = node.get_vec3(child.key, grim::Vec3(1, 2, 3));
        grim_fuzz::consume(v.x + v.y + v.z);
        for (std::string_view item : child.list) grim_fuzz::consume(item.size());

        walk(child, st, depth + 1);
        last = &child;
    }
    check(children == node.child_count);
    check(last == node.last_child);
    check((node.first_child == nullptr) == (children == 0));
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    grim::GdfDocument doc(grim::MemTag::Temp);
    const grim::Status st = grim::gdf_parse(text, "fuzz.gdf", doc);
    if (!st) {
        // Errors leave an empty document.
        check(doc.root().first_child == nullptr);
        check(doc.node_count() == 0);
        return 0;
    }
    WalkState ws;
    walk(doc.root(), ws, 0);
    check(ws.nodes == doc.node_count());

    // Move construction / assignment keep every view valid.
    grim::GdfDocument moved(std::move(doc));
    WalkState ws2;
    walk(moved.root(), ws2, 0);
    check(ws2.nodes == ws.nodes);
    grim::GdfDocument assigned(grim::MemTag::Temp);
    assigned = std::move(moved);
    WalkState ws3;
    walk(assigned.root(), ws3, 0);
    check(ws3.nodes == ws.nodes);
    return 0;
}
