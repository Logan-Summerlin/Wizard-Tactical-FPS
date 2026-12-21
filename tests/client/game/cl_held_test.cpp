// Held foci (game/client/cl_held.h): held.gdf's loader, the fallback by slot for an item it
// lacks (reported once), the class table, and that the shipped file covers every item.
#include <fstream>
#include <sstream>
#include <string>

#include "doctest.h"

#include "game/client/cl_held.h"

namespace {

using namespace game;

std::string read_file(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

}  // namespace

TEST_CASE("held: the loader maps items to focus classes and skips what it does not understand") {
    HeldTable t;
    REQUIRE(t.parse("held hex_wand { focus wand }\n"
                    "held void_lance { focus lance }\n"
                    "held odd { focus sword }\n"      // unknown class: skipped
                    "item dagger { focus dagger }\n"  // not a held statement: skipped
                    "held rift_seed { focus none }\n",
                    "test")
                .ok());
    CHECK(t.count() == 3);
    FocusClass f = FocusClass::Count;
    REQUIRE(t.find("hex_wand", &f));
    CHECK(f == FocusClass::Wand);
    REQUIRE(t.find("void_lance", &f));
    CHECK(f == FocusClass::Lance);
    REQUIRE(t.find("rift_seed", &f));
    CHECK(f == FocusClass::None);
    CHECK_FALSE(t.find("odd", &f));
    CHECK_FALSE(t.find("dagger", &f));
    CHECK_FALSE(t.parse("held x {", "broken").ok());
}

TEST_CASE("held: an item the file lacks is held by its slot") {
    CHECK(focus_class_by_slot(ItemSlot::Melee) == FocusClass::Dagger);
    CHECK(focus_class_by_slot(ItemSlot::Secondary) == FocusClass::Wand);
    CHECK(focus_class_by_slot(ItemSlot::Primary) == FocusClass::Staff);
    CHECK(focus_class_by_slot(ItemSlot::Utility) == FocusClass::Thrown);
    CHECK(focus_class_by_slot(ItemSlot::Objective) == FocusClass::None);
    CHECK(focus_class_by_slot(ItemSlot::Equipment) == FocusClass::None);

    HeldTable t;
    REQUIRE(t.parse("held fireball_staff { focus censer }\n", "test").ok());
    ItemDef listed;
    listed.name.assign("fireball_staff");
    listed.slot = ItemSlot::Primary;
    ItemDef missing;
    missing.name.assign("prism_wand");
    missing.slot = ItemSlot::Secondary;
    missing.id = 70;
    grim::u64 reported[4] = {};
    CHECK(held_focus_of(t, listed, reported) == FocusClass::Censer);
    CHECK(reported[1] == 0);
    CHECK(held_focus_of(t, missing, reported) == FocusClass::Wand);
    CHECK(reported[1] == (grim::u64{1} << 6));  // reported once (id 70)
    CHECK(held_focus_of(t, missing, reported) == FocusClass::Wand);
}

TEST_CASE("held: the classes name their world model and draw sound; thrown and none hold nothing") {
    CHECK(std::string(focus_world_model(FocusClass::Staff)) == "world/w_staff");
    CHECK(std::string(focus_world_model(FocusClass::Censer)) == "world/w_censer");
    CHECK(std::string(focus_world_model(FocusClass::Thrown)).empty());
    CHECK(std::string(focus_world_model(FocusClass::None)).empty());
    CHECK(std::string(focus_draw_sound(FocusClass::Dagger)) == "player/draw_blade");
    CHECK(std::string(focus_draw_sound(FocusClass::Tome)) == "player/draw_tome");
    for (grim::u32 i = 0; i < kFocusClassCount; ++i) {
        FocusClass back = FocusClass::Count;
        REQUIRE(focus_class_from_name(focus_class_name(static_cast<FocusClass>(i)), &back));
        CHECK(back == static_cast<FocusClass>(i));
    }
}

TEST_CASE("held: content/defs/held.gdf lists every item of items.gdf") {
    const std::string held_text = read_file("content/defs/held.gdf");
    const std::string items_text = read_file("content/defs/items.gdf");
    REQUIRE(!held_text.empty());
    REQUIRE(!items_text.empty());
    HeldTable held;
    REQUIRE(held.parse(held_text, "content/defs/held.gdf").ok());
    ItemTable items;
    REQUIRE(items.load_gdf(items_text, "content/defs/items.gdf").ok());
    REQUIRE(items.count() > 10);
    for (grim::u32 i = 0; i < items.count(); ++i) {
        FocusClass f = FocusClass::Count;
        INFO(items.at(i).name.c_str());
        CHECK(held.find(items.at(i).name.view(), &f));
    }
}
