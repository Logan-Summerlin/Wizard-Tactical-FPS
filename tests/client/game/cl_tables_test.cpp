// The client's own tables: footsteps by surface (cl_footsteps.h), held foci (cl_held.h), the maps of Play Offline
// (cl_maps.h), the character roster (cl_roster.h), the team colours (cl_team_colors.h) and a map's glows and flames
// (cl_map_fx.h); their loaders and what the shipped files must contain.
#include <cmath>
#include <memory>
#include <set>
#include <string>

#include "doctest.h"

#include "game/client/cl_footsteps.h"
#include "game/client/cl_held.h"
#include "game/client/cl_map_fx.h"
#include "game/client/cl_maps.h"
#include "game/client/cl_roster.h"
#include "game/client/cl_team_colors.h"
#include "game/shared/game_types.h"
#include "game/shared/surfaces.h"
#include "test_support.h"

namespace {

using namespace game;
using doctest::Approx;
using grim_test::read_source_text;

// WCAG 2 relative luminance.
double luminance(grim::Rgba8 c) {
    const auto linear = [](double v) {
        v /= 255.0;
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b);
}

}  // namespace

TEST_CASE("footsteps: the surface id picks the set; unknown ids sound like the first surface") {
    SurfaceSounds t;
    REQUIRE(t.parse(R"(
        surface stone {
            footsteps [ "player/footstep_stone1" "player/footstep_stone2" ]
            land_sound "player/land"
        }
        surface glass {
            footsteps [ "player/footstep_stone1" ]
            footstep_pitch 1.4
            footstep_volume 0.9
        }
        surface metal {
            footsteps [ "player/footstep_metal1" ]
            land_sound "player/land_hard"
        }
        surface sky { footsteps [ ] }
    )",
                    "test")
                .ok());
    CHECK(t.count() == 4);
    CHECK(surface_footstep(t, 1, 0).name == "player/footstep_stone1");
    CHECK(surface_footstep(t, 1, 3).name == "player/footstep_stone2");  // the variant modulo the set
    CHECK(surface_footstep(t, 2, 7).pitch == Approx(1.4f));
    CHECK(surface_footstep(t, 2, 7).volume == Approx(0.9f));
    CHECK(surface_footstep(t, 4, 0).name.empty());
    for (const u8 unknown : {u8{0}, u8{99}}) CHECK(surface_footstep(t, unknown, 1).name == "player/footstep_stone2");

    StepSound extra;
    StepSound land = surface_landing(t, 1, false, &extra);
    CHECK((land.name == "player/land" && land.volume == 1.0f && extra.name.empty()));
    land = surface_landing(t, 1, true, &extra);  // a hard one adds land_hard
    CHECK((land.name == "player/land" && land.volume < 1.0f && extra.name == "player/land_hard"));
    land = surface_landing(t, 3, true, &extra);  // metal lands hard already: once
    CHECK((land.name.empty() && extra.name == "player/land_hard"));
    CHECK((cloth_sound(0) == "player/cloth1" && cloth_sound(5) == "player/cloth3"));

    t.load_builtin();  // without content the steps are stone
    CHECK(surface_footstep(t, 5, 2).name == "player/footstep_stone3");
}

TEST_CASE("footsteps: the shipped surfaces.gdf numbers its surfaces as the game does") {
    const std::string text = read_source_text("content/defs/surfaces.gdf");
    SurfaceSounds sounds;
    SurfaceTable ids;
    REQUIRE((sounds.parse(text, "surfaces.gdf").ok() && ids.parse(text, "surfaces.gdf").ok()));
    CHECK(sounds.count() == ids.count());
    for (const char* name : {"stone", "dirt", "grass", "metal", "water", "snow", "ice", "carpet", "mud"}) {
        INFO(name);
        CHECK(surface_footstep(sounds, ids.find(name), 0).name == std::string("player/footstep_") + name + "1");
    }
    StepSound extra;
    CHECK(surface_landing(sounds, ids.find("water"), false, &extra).name == "player/land_water");
    CHECK(surface_landing(sounds, ids.find("snow"), false, &extra).name == "player/land_soft");
}

TEST_CASE("held: items map to focus classes; an item the file lacks is held by its slot, reported once") {
    HeldTable t;
    REQUIRE(t.parse("held hex_wand { focus wand }\n"
                    "held odd { focus sword }\n"      // unknown class: skipped
                    "item dagger { focus dagger }\n"  // not a held statement: skipped
                    "held rift_seed { focus none }\n",
                    "test")
                .ok());
    CHECK(t.count() == 2);
    FocusClass f = FocusClass::Count;
    CHECK((t.find("hex_wand", &f) && f == FocusClass::Wand));
    CHECK((t.find("rift_seed", &f) && f == FocusClass::None));
    CHECK_FALSE((t.find("odd", &f) || t.find("dagger", &f)));

    ItemDef item;
    item.slot = ItemSlot::Primary;
    item.id = 70;
    u64 reported[4] = {};
    item.name.assign("hex_wand");
    CHECK((held_focus_of(t, item, reported) == FocusClass::Wand && reported[1] == 0));
    item.name.assign("missing");
    CHECK((held_focus_of(t, item, reported) == FocusClass::Staff && reported[1] == (u64{1} << 6)));
    CHECK(focus_class_by_slot(ItemSlot::Melee) == FocusClass::Dagger);
    CHECK(focus_class_by_slot(ItemSlot::Secondary) == FocusClass::Wand);
    CHECK(focus_class_by_slot(ItemSlot::Utility) == FocusClass::Thrown);
    CHECK(focus_class_by_slot(ItemSlot::Objective) == FocusClass::None);

    CHECK((focus_in_hand(FocusClass::Staff) && !focus_in_hand(FocusClass::Thrown) && !focus_in_hand(FocusClass::None)));
    CHECK(item_world_model("hex_wand").view() == "world/w_hex_wand");
    CHECK(std::string(focus_draw_sound(FocusClass::Dagger)) == "player/draw_blade");
    for (u32 i = 0; i < kFocusClassCount; ++i) {
        const FocusClass c = static_cast<FocusClass>(i);
        CHECK((focus_class_from_name(focus_class_name(c), &f) && f == c));
    }

    ItemTable items;  // the shipped file covers every item
    REQUIRE(t.parse(read_source_text("content/defs/held.gdf"), "held.gdf").ok());
    REQUIRE(items.load_gdf(read_source_text("content/defs/items.gdf"), "items.gdf").ok());
    for (u32 i = 0; i < items.count(); ++i) {
        INFO(items.at(i).name.c_str());
        CHECK(t.find(items.at(i).name.view(), &f));
    }
}

TEST_CASE("maps: the menu offers the compiled maps in file order and remembers the choice") {
    MapList list;
    REQUIRE(list.parse(read_source_text("content/defs/maps.gdf"), "maps.gdf").ok());
    CHECK((list.count() == 5 && list.at(0).name.view() == "ashford_keep" && list.find("frostmere_harbor") == 4));
    for (u32 i = 0; i < list.count(); ++i) {
        const MapInfo& m = list.at(i);
        CHECK((!m.title.empty() && !m.sky.empty() && !m.description.empty()));
        CHECK(m.description.size() <= 56);  // one row of the Play Offline panel
    }

    REQUIRE(list.parse("map a { title \"A\" }\nmap b { title \"B\" }\nfoo bar { }\nmap c { title \"C\" }\n", "t").ok());
    CHECK((list.count() == 3 && list.find("bar") == -1));
    const auto exists = [](std::string_view name, void* built) {
        return static_cast<const std::set<std::string, std::less<>>*>(built)->contains(name);
    };
    std::set<std::string, std::less<>> built = {"a", "c"};
    u8 available[kMaxMapInfos];
    REQUIRE(maps_available(list, exists, &built, available) == 2);
    CHECK((available[0] == 0 && available[1] == 2));
    CHECK(map_choice(list, available, 2, "c", "a") == 1);
    CHECK(map_choice(list, available, 2, "b", "c") == 1);  // b is not built: the fallback
    CHECK(map_choice(list, available, 2, "zzz", "zzz") == 0);
    CHECK(map_choice(list, available, 2, kMapRandom, "a") == 2);  // the Random entry
    built.clear();
    CHECK(maps_available(list, exists, &built, available) == 0);
    CHECK(map_choice(list, available, 0, kMapRandom, "a") == 0);
}

TEST_CASE("roster: every team has its own characters, and neighbouring slots differ") {
    std::set<std::string> models = {kPlainCharacterModel, kDummyModel};
    for (const u8 team : {u8{kTeamCovenant}, u8{kTeamWardens}}) {
        for (u32 i = 0; i < kRosterPerTeam; ++i) {
            const std::string model = roster_model_at(team, i);
            CHECK(model.starts_with("characters/"));
            CHECK(models.insert(model).second);  // no two alike
        }
        CHECK(std::string(roster_model_at(team, kRosterPerTeam)) == kPlainCharacterModel);  // out of range
        for (const auto& [first, step] : {std::pair(0u, 1u), std::pair(5u, 1u), std::pair(0u, 2u), std::pair(1u, 2u)}) {
            std::set<std::string> five;
            for (u32 i = 0; i < 5; ++i) five.insert(roster_model(team, first + step * i));
            CHECK(five.size() == 5);
        }
        CHECK(std::string(roster_model(team, 31)) == roster_model_at(team, 31 % kRosterPerTeam));  // it repeats
    }
    std::set<std::string> ten;
    for (u32 slot = 0; slot < 2 * kRosterPerTeam; ++slot) ten.insert(roster_model(kTeamNone, slot));
    CHECK((ten.size() == 2 * kRosterPerTeam && !ten.contains(kPlainCharacterModel)));  // no team: anyone of either
    CHECK(std::string(roster_model(200, 4)) == kPlainCharacterModel);
}

TEST_CASE("team colours: light against dark, legible on the HUD's panels") {
    const auto luma = [](grim::Vec3 v) { return 0.299f * v.x + 0.587f * v.y + 0.114f * v.z; };
    const grim::Vec3 covenant = team_mask_color(kTeamCovenant), wardens = team_mask_color(kTeamWardens);
    CHECK((covenant.x > 4.0f * covenant.y && wardens.z > wardens.x));  // crimson and sky blue
    CHECK(luma(wardens) > 2.5f * luma(covenant));
    CHECK(luma(team_rim_color(kTeamNone)) == 0.0f);  // minions have no rim
    CHECK((team_rim_color(kTeamCovenant).x > 0.9f && team_rim_color(kTeamWardens).z > 0.9f));
    for (const u8 team : {u8{kTeamNone}, u8{kTeamCovenant}, u8{kTeamWardens}}) {
        const double contrast = (luminance(team_ui_color(team)) + 0.05) / (luminance(grim::rgba8(12, 12, 16)) + 0.05);
        CHECK(contrast >= 4.5);  // WCAG AA for small text
    }
    CHECK(luminance(team_ui_color(kTeamWardens)) > 2.0 * luminance(team_ui_color(kTeamCovenant)));
}

TEST_CASE("map fx: a lantern's halo and a torch's flame are drawn as the mapper set them") {
    REQUIRE(grim::sprite_defs_parse(R"(
        sprite glow_soft { texture "sprites/glow_soft" frames 1 columns 1 rows 1 frame_size 64 64 fps 0 render glow }
        sprite flame { texture "sprites/flame" frames 8 columns 8 rows 1 frame_size 32 64 fps 12 loop true }
    )",
                                    "test", false)
                .ok());
    const auto fx = std::make_unique<MapFx>();
    map_fx_parse(R"({ "classname" "worldspawn" }
        { "classname" "env_glow" "origin" "10 20 30" "model" "sprites/glow_soft" "rendercolor" "255 0 51"
          "renderamt" "51" "scale" "0.5" "fade_distance" "1000" }
        { "classname" "env_glow" "origin" "0 0 8" }
        { "classname" "env_sprite" "origin" "1 2 3" "model" "sprites/flame" "scale" "0.75" "framerate" "24" }
        { "classname" "env_sprite" "origin" "4 5 6" "model" "sprites/flame" }
        { "classname" "env_sprite" "spawnflags" "1" "model" "sprites/flame" }
        { "classname" "env_sprite" "model" "sprites/no_such_sprite" })",
                 fx.get());
    REQUIRE((fx->glow_count == 2 && fx->sprite_count == 2));  // not the switched-off or the unknown sprite
    const grim::GlowDesc& glow = fx->glows[0];
    CHECK((glow.id != 0 && glow.origin == grim::Vec3(10, 20, 30) && glow.sprite == grim::sprite_find("glow_soft")));
    CHECK((glow.size == Approx(32.0f) && glow.fade_distance == Approx(1000.0f)));
    CHECK((glow.color.x == Approx(1.0f) && glow.color.z == Approx(0.2f) && glow.color.w == Approx(0.2f)));
    CHECK((fx->glows[1].size == Approx(64.0f) && fx->glows[1].fade_distance == Approx(2048.0f)));  // defaults
    CHECK((fx->sprites[0].desc.sprite == grim::sprite_find("flame") && fx->sprites[0].desc.scale == Approx(0.75f)));
    CHECK(fx->sprites[0].desc.origin == grim::Vec3(1, 2, 3));
    CHECK(fx->sprites[0].rate == Approx(2.0f));  // 24 frames a second of a 12 fps sprite
    CHECK(fx->sprites[0].phase != fx->sprites[1].phase);
    map_fx_parse("{ \"classname\" \"worldspawn\" }", fx.get());  // a new map
    CHECK((fx->glow_count == 0 && fx->sprite_count == 0));
    grim::sprite_defs_clear();
}
