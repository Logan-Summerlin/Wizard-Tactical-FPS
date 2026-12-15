// grimc: collision brushes from .map brushes (planes, polytopes, bevels,
// contents, entity roles) and the brush tracer.
#include <doctest.h>

#include <string>

#include "engine/formats/gbsp.h"
#include "tools/grimc/brush_trace.h"
#include "tools/grimc/map_brushes.h"

using namespace grimc;
namespace gb = grim::gbsp;

namespace {

// Valve 220 box brush text with one texture (or per-face list of 6).
std::string box_brush(double x0, double y0, double z0, double x1, double y1, double z1,
                      const std::vector<std::string>& tex) {
    auto t = [&](int i) { return tex.size() == 6 ? tex[static_cast<size_t>(i)] : tex[0]; };
    auto p = [](double a, double b, double c) { return "( " + fmt_num(a) + " " + fmt_num(b) + " " + fmt_num(c) + " ) "; };
    const std::string ax = " [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1\n";
    std::string s = "{\n";
    s += p(x0, y0, z0) + p(x1, y0, z0) + p(x1, y1, z0) + t(0) + ax;  // -z
    s += p(x1, y1, z1) + p(x1, y0, z1) + p(x0, y0, z1) + t(1) + ax;  // +z
    s += p(x1, y0, z1) + p(x1, y0, z0) + p(x0, y0, z0) + t(2) + ax;  // -y
    s += p(x0, y1, z0) + p(x1, y1, z0) + p(x1, y1, z1) + t(3) + ax;  // +y
    s += p(x0, y0, z0) + p(x0, y1, z0) + p(x0, y1, z1) + t(4) + ax;  // -x
    s += p(x1, y1, z1) + p(x1, y1, z0) + p(x1, y0, z0) + t(5) + ax;  // +x
    return s + "}\n";
}

// A wedge rising toward +x over x0..x1 (y0..y1, z0..z1): 5 faces.
std::string wedge_brush(double x0, double y0, double z0, double x1, double y1, double z1) {
    auto p = [](double a, double b, double c) { return "( " + fmt_num(a) + " " + fmt_num(b) + " " + fmt_num(c) + " ) "; };
    const std::string ax = " [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1\n";
    std::string s = "{\n";
    s += p(x0, y0, z0) + p(x1, y0, z0) + p(x1, y1, z0) + "gb_trim" + ax;          // bottom (-z)
    s += p(x1, y0, z1) + p(x1, y0, z0) + p(x0, y0, z0) + "gb_trim" + ax;          // -y
    s += p(x0, y1, z0) + p(x1, y1, z0) + p(x1, y1, z1) + "gb_trim" + ax;          // +y
    s += p(x1, y1, z1) + p(x1, y1, z0) + p(x1, y0, z0) + "gb_trim" + ax;          // +x
    s += p(x0, y0, z0) + p(x0, y1, z0) + p(x1, y1, z1) + "gb_blue" + ax;          // slope
    return s + "}\n";
}

MapFile make_map(const std::string& world_brushes, const std::string& extra_entities = {}) {
    std::string text = "{\n\"classname\" \"worldspawn\"\n\"mapversion\" \"220\"\n" + world_brushes + "}\n" + extra_entities;
    return parse_map(text, "test.map");
}

}  // namespace

TEST_CASE("brushes: box polytope, planes and no bevels") {
    const MapFile m = make_map(box_brush(0, 0, 0, 64, 32, 16, {"gb_floor"}));
    const CollisionBuild c = build_collision(m, MaterialDb{});
    REQUIRE(c.models.size() == 1);
    REQUIRE(c.models[0].brushes.size() == 1);
    const CollisionBrush& b = c.models[0].brushes[0];
    CHECK(b.contents == gb::kContentsSolid);
    CHECK(b.sides.size() == 6);
    CHECK(c.bevels == 0);
    CHECK(b.bounds.mins.x == 0);
    CHECK(b.bounds.maxs.x == 64);
    CHECK(b.bounds.maxs.y == 32);
    CHECK(b.bounds.maxs.z == 16);
    // Every side plane faces out: the centre is behind all of them.
    const DVec3 centre(32, 16, 8);
    for (const CollisionSide& s : b.sides) {
        CHECK(s.plane.distance(centre) < 0);
        CHECK(length(s.plane.normal) == doctest::Approx(1.0));
    }
}

TEST_CASE("brushes: wedge gets axial bevels") {
    const MapFile m = make_map(wedge_brush(0, 0, 0, 128, 64, 64));
    const CollisionBuild c = build_collision(m, MaterialDb{});
    REQUIRE(c.models[0].brushes.size() == 1);
    const CollisionBrush& b = c.models[0].brushes[0];
    CHECK(b.bounds.maxs.z == 64);
    CHECK(b.bounds.mins.x == 0);
    // 5 faces + bevels for -x (missing: the slope reaches x0 at the bottom) and +z (top edge).
    int bevels = 0;
    for (const CollisionSide& s : b.sides) {
        if (!s.bevel) continue;
        ++bevels;
        const bool minus_x = s.plane.normal.x == -1.0 && s.plane.dist == 0.0;
        const bool plus_z = s.plane.normal.z == 1.0 && s.plane.dist == 64.0;
        CHECK((minus_x || plus_z));
    }
    CHECK(bevels == 2);
    CHECK(b.sides.size() == 7);
    // Bevels never cut the brush: every polytope corner is behind them.
    for (const CollisionSide& s : b.sides) {
        CHECK(s.plane.distance(DVec3(128, 64, 64)) <= 1e-9);
        CHECK(s.plane.distance(DVec3(0, 0, 0)) <= 1e-9);
    }
}

TEST_CASE("brushes: degenerate brushes are rejected") {
    std::vector<std::string> warnings;
    set_warning_capture(&warnings);
    // Flat box (zero height) and a brush with collinear face points.
    std::string flat = box_brush(0, 0, 0, 64, 64, 0.001, {"gb_floor"});
    std::string collinear =
        "{\n( 0 0 0 ) ( 1 0 0 ) ( 2 0 0 ) a 0 0 0 1 1\n( 0 0 0 ) ( 0 1 0 ) ( 1 1 0 ) a 0 0 0 1 1\n"
        "( 0 0 64 ) ( 1 1 64 ) ( 0 1 64 ) a 0 0 0 1 1\n( 0 0 0 ) ( 0 0 1 ) ( 0 1 1 ) a 0 0 0 1 1\n}\n";
    // Only three planes (open).
    std::string open = "{\n( 0 0 0 ) ( 0 1 0 ) ( 1 1 0 ) a 0 0 0 1 1\n( 0 0 0 ) ( 0 0 1 ) ( 0 1 1 ) a 0 0 0 1 1\n"
                       "( 0 0 0 ) ( 1 0 0 ) ( 1 0 1 ) a 0 0 0 1 1\n}\n";
    const MapFile m = make_map(flat + collinear + open + box_brush(0, 0, 0, 8, 8, 8, {"gb_floor"}));
    const CollisionBuild c = build_collision(m, MaterialDb{});
    set_warning_capture(nullptr);
    CHECK(c.degenerate == 3);
    CHECK(c.models[0].brushes.size() == 1);
    CHECK(warnings.size() == 3);
    CHECK(warnings[0].find("degenerate") != std::string::npos);
}

TEST_CASE("brushes: redundant and duplicate planes are dropped") {
    std::string b = box_brush(0, 0, 0, 64, 64, 64, {"gb_floor"});
    // Add a duplicate of the top face and a redundant plane outside the box.
    b.insert(b.size() - 2, "( 64 64 64 ) ( 64 0 64 ) ( 0 0 64 ) gb_floor [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1\n");
    b.insert(b.size() - 2, "( 64 64 100 ) ( 64 0 100 ) ( 0 0 100 ) gb_floor [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1\n");
    const CollisionBuild c = build_collision(make_map(b), MaterialDb{});
    REQUIRE(c.models[0].brushes.size() == 1);
    CHECK(c.models[0].brushes[0].sides.size() == 6);
}

TEST_CASE("brushes: contents from textures") {
    MaterialDb db;
    db.load(fs::path(GRIM_SOURCE_DIR) / "content/defs/materials.gdf");
    const std::string world = box_brush(0, 0, 0, 64, 64, 64, {"*water1"}) +                 // water
                              box_brush(100, 0, 0, 164, 64, 64, {"*slime0"}) +              // slime
                              box_brush(200, 0, 0, 264, 64, 64, {"clip"}) +                 // player clip
                              box_brush(300, 0, 0, 364, 64, 64, {"gb_wall", "sky_dusk", "gb_wall", "gb_wall", "gb_wall", "gb_wall"}) +
                              box_brush(400, 0, 0, 464, 64, 64, {"hint", "skip", "hint", "hint", "hint", "hint"}) +
                              box_brush(500, 0, 0, 564, 64, 64, {"nodraw"}) +
                              box_brush(600, 0, 0, 664, 64, 64, {"*water1", "skip", "*water1", "*water1", "*water1", "*water1"}) +
                              box_brush(700, 0, 0, 764, 64, 64, {"gb_wall", "*water1", "gb_wall", "gb_wall", "gb_wall", "gb_wall"});
    const CollisionBuild c = build_collision(make_map(world), db);
    const auto& br = c.models[0].brushes;
    REQUIRE(br.size() == 7);  // the hint/skip brush is excluded
    CHECK(br[0].contents == gb::kContentsWater);
    CHECK(br[1].contents == gb::kContentsSlime);
    CHECK(br[2].contents == gb::kContentsPlayerClip);
    CHECK(br[3].contents == (gb::kContentsSolid | gb::kContentsSky));
    CHECK(br[4].contents == gb::kContentsSolid);   // nodraw
    CHECK(br[5].contents == gb::kContentsWater);   // skip faces ignored
    CHECK(br[6].contents == gb::kContentsSolid);   // mixed: solid
    CHECK(c.excluded == 1);
}

TEST_CASE("brushes: entity roles, model numbering and entity contents") {
    const std::string ents =
        "{\n\"classname\" \"func_detail\"\n" + box_brush(0, 0, 0, 8, 8, 8, {"crate1"}) + "}\n" +
        "{\n\"classname\" \"func_door\"\n" + box_brush(0, 0, 0, 16, 64, 128, {"door_wood1"}) + "}\n" +
        "{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 40\"\n}\n" +
        "{\n\"classname\" \"func_group\"\n" + box_brush(20, 0, 0, 28, 8, 8, {"gb_wall"}) + "}\n" +
        "{\n\"classname\" \"trigger_hurt\"\n" + box_brush(0, 0, 0, 64, 64, 64, {"trigger"}) + "}\n" +
        "{\n\"classname\" \"func_ladder\"\n" + box_brush(0, 0, 0, 8, 64, 128, {"ladder1"}) + "}\n" +
        "{\n\"classname\" \"func_nexus\"\n" + box_brush(0, 0, 0, 64, 64, 64, {"trigger"}) + "}\n" +
        "{\n\"classname\" \"func_buyzone\"\n" + box_brush(0, 0, 0, 64, 64, 64, {"trigger"}) + "}\n" +
        "{\n\"classname\" \"func_illusionary\"\n" + box_brush(0, 0, 0, 64, 64, 64, {"gb_wall"}) + "}\n" +
        "{\n\"classname\" \"func_detail_illusionary\"\n" + box_brush(0, 0, 0, 64, 64, 64, {"gb_wall"}) + "}\n" +
        "{\n\"classname\" \"func_water\"\n" + box_brush(0, 0, 0, 64, 64, 64, {"*water1"}) + "}\n" +
        "{\n\"classname\" \"func_plat\"\n" + box_brush(0, 0, 0, 64, 64, 8, {"gb_trim"}) +
        box_brush(0, 0, 32, 16, 16, 48, {"origin"}) + "}\n";
    MaterialDb db;
    db.load(fs::path(GRIM_SOURCE_DIR) / "content/defs/materials.gdf");
    const MapFile m = make_map(box_brush(-512, -512, -16, 512, 512, 0, {"gb_floor"}), ents);
    CHECK(entity_role(m.entities[0], 0) == EntityRole::World);
    CHECK(entity_role(m.entities[1], 1) == EntityRole::MergedIntoWorld);
    CHECK(entity_role(m.entities[2], 2) == EntityRole::SubModel);
    CHECK(entity_role(m.entities[3], 3) == EntityRole::Point);
    CHECK(entity_role(m.entities[4], 4) == EntityRole::MergedIntoWorld);
    CHECK(entity_role(m.entities[10], 10) == EntityRole::MergedIntoWorld);

    const CollisionBuild c = build_collision(m, db);
    // World + door, trigger_hurt, ladder, nexus, buyzone, illusionary, water, plat.
    REQUIRE(c.models.size() == 9);
    const auto& world = c.models[0].brushes;
    REQUIRE(world.size() == 3);  // floor, detail crate, func_group box (illusionary detail excluded)
    CHECK(world[0].contents == gb::kContentsSolid);
    CHECK(world[1].contents == (gb::kContentsSolid | gb::kContentsDetail));
    CHECK(world[2].contents == gb::kContentsSolid);
    const char* expect_class[] = {"func_door", "trigger_hurt", "func_ladder", "func_nexus", "func_buyzone",
                                  "func_illusionary", "func_water", "func_plat"};
    for (size_t k = 1; k < c.models.size(); ++k) CHECK(c.models[k].classname == expect_class[k - 1]);
    CHECK(c.models[1].brushes[0].contents == gb::kContentsSolid);
    CHECK(c.models[2].brushes[0].contents == gb::kContentsTrigger);
    CHECK(c.models[3].brushes[0].contents == gb::kContentsLadder);
    CHECK(c.models[4].brushes[0].contents == gb::kContentsNexus);
    CHECK(c.models[5].brushes[0].contents == gb::kContentsBuyZone);
    CHECK(c.models[6].brushes.empty());
    CHECK(c.models[6].source_bounds.maxs.x == 64);
    CHECK(c.models[7].brushes[0].contents == gb::kContentsWater);
    // Origin brush: sets the origin, excluded from collision.
    REQUIRE(c.models[8].brushes.size() == 1);
    CHECK(c.models[8].has_origin);
    CHECK(c.models[8].origin.x == 8);
    CHECK(c.models[8].origin.z == 40);
}

TEST_CASE("brush tracer: segments against convex brushes") {
    TraceBrush box;
    box.planes = {{DVec3(1, 0, 0), 64}, {DVec3(-1, 0, 0), 0}, {DVec3(0, 1, 0), 64},
                  {DVec3(0, -1, 0), 0}, {DVec3(0, 0, 1), 64}, {DVec3(0, 0, -1), 0}};
    box.bounds.add(DVec3(0, 0, 0));
    box.bounds.add(DVec3(64, 64, 64));
    box.contents = gb::kContentsSolid;
    DVec3 n;
    CHECK(BrushTracer::clip_segment(box, DVec3(-64, 32, 32), DVec3(128, 32, 32), &n) == doctest::Approx(64.0 / 192.0));
    CHECK(n.x == -1.0);
    CHECK(BrushTracer::clip_segment(box, DVec3(-64, 100, 32), DVec3(128, 100, 32), nullptr) < 0);
    CHECK(BrushTracer::clip_segment(box, DVec3(32, 32, 32), DVec3(128, 32, 32), nullptr) == 0.0);  // starts inside
    CHECK(BrushTracer::clip_segment(box, DVec3(-64, 32, 32), DVec3(-1, 32, 32), nullptr) < 0);     // stops short

    std::vector<TraceBrush> brushes;
    for (int i = 0; i < 50; ++i) {
        TraceBrush b = box;
        const double x = i * 100.0;
        b.planes[0].dist = x + 64;
        b.planes[1].dist = -x;
        b.bounds = DBounds();
        b.bounds.add(DVec3(x, 0, 0));
        b.bounds.add(DVec3(x + 64, 64, 64));
        b.contents = (i == 49) ? (gb::kContentsSolid | gb::kContentsSky) : gb::kContentsSolid;
        brushes.push_back(b);
    }
    BrushTracer t;
    t.build(brushes);
    CHECK(t.brush_count() == 50);
    TraceResult r = t.trace(DVec3(-50, 32, 32), DVec3(10000, 32, 32), gb::kContentsSolid);
    CHECK(r.hit);
    CHECK(r.fraction == doctest::Approx(50.0 / 10050.0));
    r = t.trace(DVec3(4870, 32, 32), DVec3(10000, 32, 32), gb::kContentsSolid);
    CHECK(r.hit);
    CHECK((r.contents & gb::kContentsSky));
    CHECK(t.blocked(DVec3(70, 32, 32), DVec3(150, 32, 32), gb::kContentsSolid));
    CHECK_FALSE(t.blocked(DVec3(70, 32, 32), DVec3(90, 32, 32), gb::kContentsSolid));
    CHECK_FALSE(t.blocked(DVec3(-50, 100, 32), DVec3(10000, 100, 32), gb::kContentsSolid));
    CHECK(t.point_inside(DVec3(132, 32, 32), gb::kContentsSolid));
    CHECK_FALSE(t.point_inside(DVec3(80, 32, 32), gb::kContentsSolid));
    CHECK_FALSE(t.point_inside(DVec3(132, 32, 32), gb::kContentsWater));
}
