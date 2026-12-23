// grimc: collision brushes from .map brushes (planes, polytopes, bevels, contents, entity roles) and the brush tracer.
#include <doctest.h>

#include <array>
#include <string>
#include <vector>

#include "engine/formats/gbsp.h"
#include "tools/grimc/brush_trace.h"
#include "tools/grimc/map_brushes.h"
#include "unit/grimc/grimc_test_util.h"

using namespace grimc;
namespace gb = grim::gbsp;

namespace {

std::string face(DVec3 a, DVec3 b, DVec3 c, const std::string& texture) {
    std::string s;
    for (const DVec3& p : {a, b, c}) s += "( " + fmt_num(p.x) + " " + fmt_num(p.y) + " " + fmt_num(p.z) + " ) ";
    return s + texture + " [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1\n";
}

// The faces of a box from its lowest corner and size, in the order -z +z -y +y -x +x; `top` textures the second one.
std::string box(DVec3 lo, DVec3 size, const std::string& texture, const std::string& top = {}) {
    const DVec3 hi = lo + size;
    return "{\n" + face(lo, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, texture) +
           face(hi, {hi.x, lo.y, hi.z}, {lo.x, lo.y, hi.z}, top.empty() ? texture : top) +
           face({hi.x, lo.y, hi.z}, {hi.x, lo.y, lo.z}, lo, texture) +
           face({lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z}, hi, texture) +
           face(lo, {lo.x, hi.y, lo.z}, {lo.x, hi.y, hi.z}, texture) +
           face(hi, {hi.x, hi.y, lo.z}, {hi.x, lo.y, lo.z}, texture) + "}\n";
}

std::string entity(const std::string& classname, const std::string& brushes) {
    return "{\n\"classname\" \"" + classname + "\"\n" + brushes + "}\n";
}

CollisionBuild build(const std::string& world_brushes, const std::string& entities = {}) {
    return build_collision(parse_map(entity("worldspawn", world_brushes) + entities, "test.map"),
                           grimc_test::shipped_materials());
}

const DVec3 kUnit(64, 64, 64);

}  // namespace

TEST_CASE("brushes: polytopes, axial bevels and redundant planes") {
    CollisionBuild c = build(box({0, 0, 0}, {64, 32, 16}, "gb_floor"));
    REQUIRE(c.models.size() == 1);
    REQUIRE(c.models[0].brushes.size() == 1);
    const CollisionBrush& b = c.models[0].brushes[0];
    CHECK(b.contents == gb::kContentsSolid);
    CHECK(b.sides.size() == 6);
    CHECK(c.bevels == 0);
    CHECK(length(b.bounds.mins) == 0);
    CHECK(length(b.bounds.maxs - DVec3(64, 32, 16)) == 0);
    for (const CollisionSide& s : b.sides) {  // the normals point out
        CHECK(s.plane.distance(DVec3(32, 16, 8)) < 0);
        CHECK(length(s.plane.normal) == doctest::Approx(1.0));
    }

    // A wedge that rises toward +x: 5 faces, and bevels at -x and +z, where only an edge touches the bounds.
    c = build("{\n" + face({0, 0, 0}, {128, 0, 0}, {128, 64, 0}, "gb_trim") +
              face({128, 0, 64}, {128, 0, 0}, {0, 0, 0}, "gb_trim") +
              face({0, 64, 0}, {128, 64, 0}, {128, 64, 64}, "gb_trim") +
              face({128, 64, 64}, {128, 64, 0}, {128, 0, 0}, "gb_trim") +
              face({0, 0, 0}, {0, 64, 0}, {128, 64, 64}, "gb_blue") + "}\n");
    REQUIRE(c.models[0].brushes.size() == 1);
    const CollisionBrush& wedge = c.models[0].brushes[0];
    CHECK(wedge.sides.size() == 7);
    CHECK(c.bevels == 2);
    for (const CollisionSide& s : wedge.sides) {
        CHECK(s.plane.distance(DVec3(128, 64, 64)) <= 1e-9);  // no plane cuts a corner off
        CHECK(s.plane.distance(DVec3(0, 0, 0)) <= 1e-9);
        if (!s.bevel) continue;
        CHECK(((s.plane.normal.x == -1.0 && s.plane.dist == 0.0) || (s.plane.normal.z == 1.0 && s.plane.dist == 64.0)));
    }

    // A second top face and a plane outside the box.
    std::string redundant = box({0, 0, 0}, kUnit, "gb_floor");
    redundant.insert(redundant.size() - 2, face({64, 64, 64}, {64, 0, 64}, {0, 0, 64}, "gb_floor") +
                                               face({64, 64, 100}, {64, 0, 100}, {0, 0, 100}, "gb_floor"));
    CHECK(build(redundant).models[0].brushes.at(0).sides.size() == 6);
}

TEST_CASE("brushes: degenerate brushes are rejected with a warning") {
    const std::string flat = box({0, 0, 0}, {64, 64, 0.001}, "gb_floor");
    const std::string two = face({0, 0, 0}, {0, 1, 0}, {1, 1, 0}, "a") + face({0, 0, 0}, {0, 0, 1}, {0, 1, 1}, "a");
    const std::string collinear = "{\n" + face({0, 0, 0}, {1, 0, 0}, {2, 0, 0}, "a") + two +
                                  face({0, 0, 64}, {1, 1, 64}, {0, 1, 64}, "a") + "}\n";
    const std::string open = "{\n" + two + face({0, 0, 0}, {1, 0, 0}, {1, 0, 1}, "a") + "}\n";
    std::vector<std::string> warnings;
    set_warning_capture(&warnings);
    const CollisionBuild c = build(flat + collinear + open + box({0, 0, 0}, {8, 8, 8}, "gb_floor"));
    set_warning_capture(nullptr);
    CHECK(c.degenerate == 3);
    CHECK(c.models[0].brushes.size() == 1);
    REQUIRE(warnings.size() == 3);
    CHECK(warnings[0].find("degenerate") != std::string::npos);
}

TEST_CASE("brushes: contents from textures") {
    const struct {
        const char* texture;
        const char* top;
        u32 contents;  // 0: no collision brush
    } cases[] = {
        {"*water1", "", gb::kContentsWater},
        {"*slime0", "", gb::kContentsSlime},
        {"clip", "", gb::kContentsPlayerClip},
        {"gb_wall", "sky_dusk", gb::kContentsSolid | gb::kContentsSky},
        {"hint", "skip", 0},
        {"nodraw", "", gb::kContentsSolid},
        {"*water1", "skip", gb::kContentsWater},
        {"gb_wall", "*water1", gb::kContentsSolid},
    };
    for (const auto& c : cases) {
        CAPTURE(c.texture);
        const CollisionBuild built = build(box({0, 0, 0}, kUnit, c.texture, c.top));
        const std::vector<CollisionBrush>& brushes = built.models[0].brushes;
        CHECK(brushes.size() == (c.contents ? 1 : 0));
        CHECK(built.excluded == (c.contents ? 0 : 1));
        if (c.contents) CHECK(brushes.at(0).contents == c.contents);
    }
}

TEST_CASE("brushes: entity roles, model numbering and entity contents") {
    // Detail and groups are merged into the world, point entities have no model.
    const std::string merged = entity("func_detail", box({0, 0, 0}, {8, 8, 8}, "crate1")) +
                               entity("info_player_start", "\"origin\" \"0 0 40\"\n") +
                               entity("func_group", box({20, 0, 0}, {8, 8, 8}, "gb_wall")) +
                               entity("func_detail_illusionary", box({0, 0, 0}, kUnit, "gb_wall"));
    CollisionBuild c = build(box({-512, -512, -16}, {1024, 1024, 16}, "gb_floor"), merged);
    REQUIRE(c.models.size() == 1);
    REQUIRE(c.models[0].brushes.size() == 3);  // not the illusionary detail
    CHECK(c.models[0].brushes[0].contents == gb::kContentsSolid);
    CHECK(c.models[0].brushes[1].contents == (gb::kContentsSolid | gb::kContentsDetail));
    CHECK(c.models[0].brushes[2].contents == gb::kContentsSolid);

    // Every other brush entity is a model, numbered in the order of the map.
    const struct {
        const char* classname;
        const char* texture;
        u32 contents;
    } models[] = {
        {"func_door", "door_wood1", gb::kContentsSolid},   {"trigger_hurt", "trigger", gb::kContentsTrigger},
        {"func_ladder", "ladder1", gb::kContentsLadder},   {"func_nexus", "trigger", gb::kContentsNexus},
        {"func_buyzone", "trigger", gb::kContentsBuyZone}, {"func_illusionary", "gb_wall", 0},
        {"func_water", "*water1", gb::kContentsWater},
    };
    std::string entities = merged;
    for (const auto& m : models) entities += entity(m.classname, box({0, 0, 0}, kUnit, m.texture));
    // An origin brush sets the origin and has no collision.
    entities += entity("func_plat", box({0, 0, 0}, {64, 64, 8}, "gb_trim") + box({0, 0, 32}, {16, 16, 16}, "origin"));
    c = build(box({-512, -512, -16}, {1024, 1024, 16}, "gb_floor"), entities);
    REQUIRE(c.models.size() == std::size(models) + 2);
    for (size_t i = 0; i < std::size(models); ++i) {
        CAPTURE(models[i].classname);
        const auto& built = c.models[i + 1];
        CHECK(built.classname == models[i].classname);
        CHECK(built.source_bounds.maxs.x == 64);
        CHECK(built.brushes.size() == (models[i].contents ? 1 : 0));
        if (models[i].contents) CHECK(built.brushes.at(0).contents == models[i].contents);
    }
    CHECK(c.models.back().brushes.size() == 1);
    CHECK(c.models.back().has_origin);
    CHECK(length(c.models.back().origin - DVec3(8, 8, 40)) == 0);
}

TEST_CASE("brush tracer: segments against convex brushes") {
    // 50 cubes of 64 units, one every 100 units along +x; the last one is sky.
    std::vector<TraceBrush> brushes;
    for (int i = 0; i < 50; ++i) {
        const double x = i * 100.0;
        TraceBrush b;
        b.planes = {{DVec3(1, 0, 0), x + 64}, {DVec3(-1, 0, 0), -x}, {DVec3(0, 1, 0), 64},
                    {DVec3(0, -1, 0), 0},     {DVec3(0, 0, 1), 64},  {DVec3(0, 0, -1), 0}};
        b.bounds.add(DVec3(x, 0, 0));
        b.bounds.add(DVec3(x + 64, 64, 64));
        b.contents = gb::kContentsSolid | (i == 49 ? gb::kContentsSky : 0u);
        brushes.push_back(b);
    }
    DVec3 n;
    const TraceBrush& first = brushes[0];
    CHECK(BrushTracer::clip_segment(first, {-64, 32, 32}, {128, 32, 32}, &n) == doctest::Approx(64.0 / 192.0));
    CHECK(n.x == -1.0);
    CHECK(BrushTracer::clip_segment(first, {-64, 100, 32}, {128, 100, 32}, nullptr) < 0);
    CHECK(BrushTracer::clip_segment(first, {32, 32, 32}, {128, 32, 32}, nullptr) == 0.0);  // starts inside
    CHECK(BrushTracer::clip_segment(first, {-64, 32, 32}, {-1, 32, 32}, nullptr) < 0);     // stops short

    BrushTracer t;
    t.build(brushes);
    CHECK(t.trace({-50, 32, 32}, {10000, 32, 32}, gb::kContentsSolid).fraction == doctest::Approx(50.0 / 10050.0));
    const TraceResult sky = t.trace({4870, 32, 32}, {10000, 32, 32}, gb::kContentsSolid);
    CHECK(sky.hit);
    CHECK((sky.contents & gb::kContentsSky));
    CHECK(t.blocked({70, 32, 32}, {150, 32, 32}, gb::kContentsSolid));
    CHECK_FALSE(t.blocked({70, 32, 32}, {90, 32, 32}, gb::kContentsSolid));
    CHECK_FALSE(t.blocked({-50, 100, 32}, {10000, 100, 32}, gb::kContentsSolid));
    CHECK(t.point_inside({132, 32, 32}, gb::kContentsSolid));
    CHECK_FALSE(t.point_inside({80, 32, 32}, gb::kContentsSolid));
    CHECK_FALSE(t.point_inside({132, 32, 32}, gb::kContentsWater));
}
