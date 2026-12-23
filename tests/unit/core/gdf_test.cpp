// Tests for engine/core/gdf.h.
#include <doctest.h>

#include <string>
#include <utility>
#include <vector>

#include "core_test_util.h"
#include "engine/core/gdf.h"

using namespace grim;

namespace {

using Strings = std::vector<std::string>;

template <typename Views>
Strings strings(const Views& views) {
    return Strings(views.begin(), views.end());
}

void parse(const char* text, GdfDocument& doc) {
    const Status status = gdf_parse(text, "t.gdf", doc);
    REQUIRE_MESSAGE(status.ok(), (status.ok() ? "" : status.error().message));
}

std::string error_of(const std::string& text) {
    GdfDocument doc;
    const Status status = gdf_parse(text, "t.gdf", doc);
    if (status.ok()) return "";
    CHECK(status.error().code == ErrorCode::Corrupt);
    CHECK(doc.root().child_count == 0);  // cleared on error
    return status.error().message;
}

}  // namespace

TEST_CASE("GDF structure: statements, blocks, lists, comments and escapes") {
    GdfDocument doc;
    parse(R"GDF(
/* block comment
   spanning lines */
item stormcaller_staff {
    display_name "Stormcaller Staff"
    cost         2700
    resource     { type charges   charges 30   recharge_time 2.5 }
    primary_cast {
        automatic true
        falloff   0.98 per 500   // a statement on its own line keeps every token
        on_hit    [ status shock 0.10
                    fx bolt_impact ]
    }
    quote "Frost \"Shard\""
}
item other
{
}
flag
numbers -5 +3 .5
)GDF",
          doc);
    CHECK(doc.root().count("item") == 2);
    const GdfNode* item = doc.root().find("item");
    REQUIRE(item);
    CHECK(item->line == 4);
    CHECK(strings(item->values) == Strings{"stormcaller_staff"});
    CHECK(item->get_str("display_name") == "Stormcaller Staff");
    CHECK(item->get_str("quote") == "Frost \"Shard\"");
    CHECK(item->get_i32("cost", 0) == 2700);
    CHECK(item->find("cost")->line == 6);

    const GdfNode* resource = item->find("resource");
    REQUIRE(resource);
    CHECK(resource->child_count == 3);
    CHECK(resource->get_str("type") == "charges");
    CHECK(resource->get_i32("charges", 0) == 30);
    CHECK(resource->get_f32("recharge_time", 0) == 2.5f);
    const GdfNode* cast = item->find("primary_cast");
    REQUIRE(cast);
    CHECK(cast->get_bool("automatic", false));
    CHECK(strings(cast->find("falloff")->values) == Strings{"0.98", "per", "500"});
    CHECK(cast->find("on_hit")->has_list);
    CHECK(strings(cast->find("on_hit")->list) == Strings{"status", "shock", "0.10", "fx", "bolt_impact"});

    Strings keys;
    for (const GdfNode& c : doc.root().children()) keys.emplace_back(c.key);
    CHECK(keys == Strings{"item", "item", "flag", "numbers"});
    CHECK_FALSE(doc.root().find("flag")->has_block);
    CHECK(strings(doc.root().find("numbers")->values) == Strings{"-5", "+3", ".5"});
    CHECK(doc.root().find("numbers")->value_f32(2, 0) == 0.5f);

    // Accessor fallbacks: a missing key, a value of another type.
    CHECK(item->get_i32("missing", -7) == -7);
    CHECK(item->get_str("missing", "dflt") == "dflt");
    CHECK(item->get_bool("cost", true));
    CHECK(item->get_f32("display_name", 1.5f) == 1.5f);
}

TEST_CASE("GDF single-line rule") {
    // Quoted strings and numbers never start a statement; an identifier after the first value does.
    GdfDocument doc;
    parse("x { a \"q r\" \"s\" 1 b c d }\n", doc);
    const GdfNode* x = doc.root().find("x");
    REQUIRE(x);
    CHECK(strings(x->find("a")->values) == Strings{"q r", "s", "1"});
    CHECK(strings(x->find("b")->values) == Strings{"c"});
    CHECK(x->find("d")->values.empty());

    // The first line is inline, the next line is a normal statement; nested inline blocks.
    parse("s { stand 0.3 inner { k 1 } after 2\n  walk 1.1 run fast }\n", doc);
    const GdfNode* s = doc.root().find("s");
    REQUIRE(s);
    CHECK(s->find("inner")->get_i32("k", 0) == 1);
    CHECK(s->get_i32("after", 0) == 2);
    CHECK(strings(s->find("walk")->values) == Strings{"1.1", "run", "fast"});
}

TEST_CASE("GDF errors report source and line") {
    std::string deep;  // rejected instead of overflowing the stack
    for (int i = 0; i < 100; ++i) deep += "a {\n";
    for (int i = 0; i < 100; ++i) deep += "}\n";
    grim_test::check_errors(error_of, {{"a {\n  b 1\n", "t.gdf:1: unterminated block"},
                                       {"a 1\n}\n", "t.gdf:2: unexpected '}'"},
                                       {"a [ x y\n\n", "t.gdf:1: unterminated list"},
                                       {"a [ x { ]\n", "t.gdf:1: unexpected '{' inside a list"},
                                       {"a \"open\n", "t.gdf:1: newline in quoted string"},
                                       {"a 1\n/* never closed\n", "t.gdf:2: unterminated /* comment"},
                                       {"\n\n{ x 1 }\n", "t.gdf:3: unexpected '{'"},
                                       {"\"quoted\" key\n", "t.gdf:1: expected a key"},
                                       {"a [ 1 ] [ 2 ]\n", "t.gdf:1: a statement may have only one"},
                                       {"a 1 ]\n", "t.gdf:1: unexpected ']'"},
                                       {deep, "nested deeper"}});
}

TEST_CASE("GdfDocument is movable and reusable") {
    GdfDocument doc;
    parse("a 1\nb 2\n", doc);
    GdfDocument moved = std::move(doc);
    CHECK(moved.root().get_i32("b", 0) == 2);
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the documented moved-from state
    CHECK(doc.root().child_count == 0);
    parse("c 3\n", moved);
    CHECK(moved.root().find("a") == nullptr);
    CHECK(moved.root().get_i32("c", 0) == 3);
    doc = std::move(moved);
    CHECK(doc.root().get_i32("c", 0) == 3);
    parse("", doc);
    CHECK(doc.root().child_count == 0);
}
