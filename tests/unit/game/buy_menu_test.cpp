// The buy menu config strings (game/shared/buy_menu.h): what the server
// writes, what a client decodes, and the strings a client must refuse.
#include <doctest.h>

#include <string>

#include "game/shared/buy_menu.h"
#include "game/shared/items.h"

using namespace game;

namespace {

// Built-in items in the kCsItems strings, as the world writes them.
struct Tables {
    ItemTable items;
    ConfigStrings cs;
    Tables() {
        items.load_builtin();
        for (u32 i = 0; i < items.count(); ++i) cs.set(kCsItems + i + 1, items.at(i).name.view());
    }
    std::string id(const char* name) const { return std::to_string(items.find_id(name) + 1); }
};

BuyMenu sample_menu() {
    BuyMenu m;
    m.count = 2;
    m.categories[0].name.assign("primary");
    m.categories[0].count = 3;
    m.categories[0].items[0].assign("stormcaller_staff");
    m.categories[0].items[1].assign("not_an_item");  // not in the table: left out
    m.categories[0].items[2].assign("fireball_staff");
    m.categories[1].name.assign("secondary");
    m.categories[1].count = 1;
    m.categories[1].items[0].assign("hex_wand");
    return m;
}

}  // namespace

TEST_CASE("buy menu: the server's menu round-trips through the config strings by item id") {
    Tables t;
    const BuyMenu menu = sample_menu();
    buy_menu_write(&menu, t.items, t.cs);
    CHECK(std::string(t.cs.get(kCsBuyMenu)) == "primary " + t.id("stormcaller_staff") + " " + t.id("fireball_staff"));
    CHECK(std::string(t.cs.get(kCsBuyMenu + 1)) == "secondary " + t.id("hex_wand"));
    CHECK(t.cs.get(kCsBuyMenu + 2).empty());

    BuyMenu got;
    REQUIRE(buy_menu_decode(t.cs, &got));
    REQUIRE(got.count == 2);
    CHECK(got.categories[0].name.view() == "primary");
    REQUIRE(got.categories[0].count == 2);
    CHECK(got.categories[0].items[0].view() == "stormcaller_staff");
    CHECK(got.categories[0].items[1].view() == "fireball_staff");
    CHECK(got.categories[1].items[0].view() == "hex_wand");

    buy_menu_write(nullptr, t.items, t.cs);  // no menu (not Sunder): every string empty
    for (u32 c = 0; c < kCsMaxBuyMenu; ++c) CHECK(t.cs.get(kCsBuyMenu + c).empty());
    REQUIRE(buy_menu_decode(t.cs, &got));
    CHECK(got.count == 0);
}

TEST_CASE("buy menu: a malformed string is refused and leaves the output untouched") {
    Tables t;
    const std::string eleven = "primary 1 1 1 1 1 1 1 1 1 1 1";
    const char* bad[] = {"primary x", "primary 0",  "primary 63",  "primary 64",
                         "Prim@ry 1", "primary -1", "primary 1.5", eleven.c_str()};
    for (const char* text : bad) {
        CAPTURE(text);
        ConfigStrings cs = t.cs;
        cs.set(kCsBuyMenu, "secondary 1");
        cs.set(kCsBuyMenu + 1, text);
        BuyMenu out;
        out.count = 77;
        CHECK_FALSE(buy_menu_decode(cs, &out));
        CHECK(out.count == 77);
    }
    // A category with no items and strings after the first empty one.
    ConfigStrings cs = t.cs;
    cs.set(kCsBuyMenu, "  equipment  ");
    cs.set(kCsBuyMenu + 2, "ignored x");
    BuyMenu out;
    REQUIRE(buy_menu_decode(cs, &out));
    CHECK(out.count == 1);
    CHECK(out.categories[0].name.view() == "equipment");
    CHECK(out.categories[0].count == 0);
}
