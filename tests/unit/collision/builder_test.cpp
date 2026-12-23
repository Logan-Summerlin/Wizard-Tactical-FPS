// CollisionBuilder output (gbsp layout, bevels, models) and CollisionWorld::build of damaged data.
#include <doctest.h>

#include <cmath>
#include <functional>
#include <vector>

#include "collision_test_util.h"
#include "engine/core/cmd.h"
#include "unit/core/core_test_util.h"

using namespace grim;
using namespace coltest;

namespace {

// A mutable copy of builder output.
struct DataCopy {
    std::vector<gbsp::Plane> planes;
    std::vector<gbsp::Brush> brushes;
    std::vector<gbsp::BrushSide> sides;
    std::vector<gbsp::Model> models;
    explicit DataCopy(CollisionBuilder& b)
        : planes(b.planes()), brushes(b.brushes()), sides(b.sides()), models(b.models()) {}
    CollisionData view() const {
        return CollisionData{Span<const gbsp::Plane>(planes.data(), planes.size()),
                             Span<const gbsp::Brush>(brushes.data(), brushes.size()),
                             Span<const gbsp::BrushSide>(sides.data(), sides.size()),
                             Span<const gbsp::Model>(models.data(), models.size())};
    }
};

TraceResult ray_x(const CollisionWorld& w, f32 x) {
    return w.trace(Vec3(-10, 32, 32), Vec3(x, 32, 32), kZero, kZero, ~0u);
}

}  // namespace

TEST_CASE("builder emits gbsp brushes with flagged axial bevels and exact bounds") {
    CollisionBuilder b;
    CHECK(b.add_box(Vec3(0, 0, 0), Vec3(64, 32, 16)) == 0);
    CHECK(b.add_yawed_box(Vec3(200, 0, 0), Vec3(32, 16, 8), 30.0f) == 1);
    CHECK(b.add_ramp(Vec3(-200, 0, 0), Vec2(128, 64), RampDir::NegX, 30.0f) == 2);
    CHECK(add_octahedron(b, Vec3(0, 300, 0), 50.0f) == 3);
    CHECK(b.add_stairs(Vec3(0, -300, 0), RampDir::PosX, 3, 16.0f, 16.0f, 128.0f) == 4);
    const CollisionData& d = b.data();
    REQUIRE(d.models.size() == 1);
    REQUIRE(d.brushes.size() == 7);
    CHECK(d.models[0].num_brushes == 7);
    CHECK(d.models[0].head_node == -1);
    CHECK(d.brushes[0].contents == gbsp::kContentsSolid);
    for (usize i = 0; i < 3; ++i) CHECK(d.brushes[4 + i].maxs[2] == 16.0f * static_cast<f32>(i + 1));

    // The box has no bevels, the yawed box four, the ramp one (+z at its high edge), the octahedron six.
    const int bevels[4] = {0, 4, 1, 6};
    const auto refs = reference_brushes(d);
    for (usize i = 0; i < 4; ++i) {
        CAPTURE(i);
        const gbsp::Brush& brush = d.brushes[i];
        int n = 0;
        for (u32 s = 0; s < brush.num_sides; ++s) n += (d.sides[brush.first_side + s].flags & gbsp::kSideBevel) != 0;
        CHECK(n == bevels[i]);
        CHECK(approx(Vec3(brush.mins[0], brush.mins[1], brush.mins[2]), refs[i].bounds.mins, 1e-2f));
        CHECK(approx(Vec3(brush.maxs[0], brush.maxs[1], brush.maxs[2]), refs[i].bounds.maxs, 1e-2f));
    }
    for (const gbsp::Plane& p : d.planes) {
        CHECK(approx(length(Vec3(p.normal[0], p.normal[1], p.normal[2])), 1.0f, 1e-6f));
        // Types 0-2 are exactly +X, +Y and +Z.
        const bool positive_axial = p.normal[0] == 1.0f || p.normal[1] == 1.0f || p.normal[2] == 1.0f;
        CHECK((p.type < 3 && p.normal[p.type] == 1.0f) == positive_axial);
    }
}

TEST_CASE("builder models and plane sharing") {
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, 0), Vec3(10, 10, 10));
    const u32 m1 = b.begin_model(Vec3(1, 2, 3));
    CHECK(b.add_box(Vec3(20, 0, 0), Vec3(30, 10, 10), gbsp::kContentsTrigger) == 0);
    CHECK(b.add_box(Vec3(40, 0, 0), Vec3(50, 10, 10), gbsp::kContentsTrigger) == 1);
    CHECK(b.end_model() == m1);
    // World brushes added after a model still come first in the output.
    CHECK(b.add_box(Vec3(0, 20, 0), Vec3(10, 30, 10)) == 1);
    const CollisionData& d = b.data();
    REQUIRE(d.models.size() == 2);
    CHECK(d.models[0].num_brushes == 2);
    CHECK(d.models[1].first_brush == 2);
    CHECK(d.models[1].num_brushes == 2);
    CHECK(d.models[1].origin[2] == 3.0f);
    CHECK(d.models[1].mins[0] == 20.0f);
    CHECK(d.models[1].maxs[0] == 50.0f);
    CHECK(d.brushes[3].contents == gbsp::kContentsTrigger);
    CHECK(d.planes.size() < d.sides.size());  // coplanar sides share planes
    b.clear();
    CHECK(b.model_count() == 1);
    CHECK(b.data().brushes.empty());
}

TEST_CASE("builder refuses shapes without volume") {
    CollisionBuilder b;
    CHECK(b.add_box(Vec3(0, 0, 0), Vec3(0, 10, 10)) == -1);
    CHECK(b.add_box(Vec3(5, 0, 0), Vec3(0, 10, 10)) == -1);
    CHECK(b.add_box(Vec3(std::nanf(""), 0, 0), Vec3(1, 1, 1)) == -1);
    CHECK(b.add_ramp(Vec3(), Vec2(10, 10), RampDir::PosX, 90.0f) == -1);
    CHECK(b.add_ramp(Vec3(), Vec2(10, 10), RampDir::PosX, 0.0f) == -1);
    CHECK(b.add_wedge(Vec3(), Vec2(10, 10), RampDir::PosY, 5.0f, 2.0f) == -1);
    CHECK(b.add_stairs(Vec3(), RampDir::PosX, 0, 16, 16, 64) == -1);
    // Non-unit normals are normalised; one side less leaves the brush open, a coplanar one flat.
    Plane planes[6] = {Plane(Vec3(2, 0, 0), 20), Plane(Vec3(-2, 0, 0), 0), Plane(Vec3(0, 3, 0), 30),
                       Plane(Vec3(0, -3, 0), 0), Plane(Vec3(0, 0, 4), 40), Plane(Vec3(0, 0, -4), 0)};
    CHECK(b.add_convex(Span<const Plane>(planes, 5)) == -1);
    CHECK(b.add_convex(Span<const Plane>(planes, 6)) == 0);
    CHECK(b.data().brushes[0].maxs[0] == 10.0f);
    planes[5].dist = -40;
    CHECK(b.add_convex(Span<const Plane>(planes, 6)) == -1);
}

TEST_CASE("build rejects corrupt data and leaves the world empty") {
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, 0), Vec3(64, 64, 64));
    b.add_yawed_box(Vec3(200, 0, 0), Vec3(32, 16, 8), 30.0f);
    b.begin_model();
    b.add_box(Vec3(300, 0, 0), Vec3(310, 64, 64));
    b.end_model();
    const struct {
        const char* what;
        std::function<void(DataCopy&)> damage;
    } cases[] = {
        {"model brush range overflow",
         [](DataCopy& c) {
             c.models[1].first_brush = 0xFFFFFFF0u;
             c.models[1].num_brushes = 0x20u;
         }},
        {"brush side range", [](DataCopy& c) { c.brushes[1].num_sides = 1000; }},
        {"side plane index", [](DataCopy& c) { c.sides[3].plane = static_cast<u32>(c.planes.size()); }},
        {"plane normal NaN", [](DataCopy& c) { c.planes[0].normal[1] = std::nanf(""); }},
        {"plane normal zero", [](DataCopy& c) { c.planes[0] = gbsp::Plane{}; }},
        {"plane distance infinite", [](DataCopy& c) { c.planes[0].dist = INFINITY; }},
        {"model origin infinite", [](DataCopy& c) { c.models[1].origin[0] = INFINITY; }},
    };
    grim_test::LogCapture log;
    CollisionWorld w;
    for (const auto& c : cases) {
        CAPTURE(c.what);
        build(w, b);
        CHECK(ray_x(w, 100).hit());
        DataCopy data(b);
        c.damage(data);
        CHECK(w.build(data.view()).code() == ErrorCode::Corrupt);
        CHECK_FALSE(w.built());
        CHECK_FALSE(ray_x(w, 100).hit());
    }
}

TEST_CASE("build drops unusable brushes but keeps the rest") {
    CollisionBuilder b;
    for (const f32 x : {0.0f, 100.0f, 200.0f}) b.add_box(Vec3(x, 0, 0), Vec3(x + 64, 64, 64));
    DataCopy c(b);
    c.brushes[0].contents = 0;       // never participates
    c.brushes[1].num_sides = 5;      // open
    c.brushes[2].mins[0] = 1000.0f;  // stored bounds are ignored
    c.brushes[2].maxs[0] = 1001.0f;
    grim_test::LogCapture log;
    CollisionWorld w;
    REQUIRE(w.build(c.view()).ok());
    CHECK(w.stats().brushes == 1);
    CHECK(w.stats().dropped_brushes == 2);
    CHECK(ray_x(w, 300).brush == 2);
    CHECK(approx(ray_x(w, 300).end_pos.x, 200.0f - kEps));
}

TEST_CASE("build normalises planes that are not unit length") {
    CollisionBuilder b;
    b.add_box(Vec3(100, -64, -64), Vec3(164, 64, 64));
    DataCopy c(b);
    for (gbsp::Plane& p : c.planes) {
        for (f32& n : p.normal) n *= 2.0f;
        p.dist *= 2.0f;
    }
    CollisionWorld w;
    REQUIRE(w.build(c.view()).ok());
    CHECK(approx(ray_x(w, 300).end_pos.x, 100.0f - kEps));
    CHECK(approx(ray_x(w, 300).normal, Vec3(-1, 0, 0)));
}

TEST_CASE("build with no models treats every brush as the world") {
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, 0), Vec3(64, 64, 64));
    CollisionData d = b.data();
    d.models = Span<const gbsp::Model>();
    CollisionWorld w;
    REQUIRE(w.build(d).ok());
    CHECK(w.model_count() == 1);
    CHECK(ray_x(w, 100).model == 0);
    REQUIRE(w.build(CollisionData{}).ok());
    CHECK_FALSE(ray_x(w, 100).hit());
}

TEST_CASE("stats and the col_stats command") {
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, 0), Vec3(64, 64, 64));
    add_octahedron(b, Vec3(200, 0, 0), 40.0f);
    b.begin_model();
    b.add_box(Vec3(300, 0, 0), Vec3(310, 64, 64));
    b.end_model();
    CollisionWorld w;
    build(w, b);
    const CollisionStats s = w.stats();
    CHECK(s.models == 2);
    CHECK(s.brushes == 3);
    CHECK(s.edge_bevels_added == 12);  // one (1,1,0)-type bevel per octahedron edge
    CHECK(s.bevel_planes == 6 + 12);
    CHECK(s.planes == 6 + 8 + 6 + 12 + 6);
    grim_test::LogCapture log;
    cmd_execute_string("col_stats");
    CHECK(log.contains("3 brushes"));
    CHECK(log.contains("2 models"));
}
