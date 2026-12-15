// CollisionBuilder output (gbsp layout, bevels, models) and
// CollisionWorld::build robustness against corrupt data.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "collision_test_util.h"
#include "engine/core/cmd.h"
#include "engine/core/log.h"

using namespace grim;
using namespace coltest;

namespace {

int bevel_count(const CollisionData& d, u32 brush) {
    int n = 0;
    const gbsp::Brush& b = d.brushes[brush];
    for (u32 s = 0; s < b.num_sides; ++s) n += (d.sides[b.first_side + s].flags & gbsp::kSideBevel) ? 1 : 0;
    return n;
}

// Mutable copy of builder output for corruption tests.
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

struct LogSilencer {
    std::vector<std::string> lines;
    LogSilencer(const LogSilencer&) = delete;
    LogSilencer& operator=(const LogSilencer&) = delete;
    LogSilencer() {
        log_set_stdout_enabled(false);
        log_add_sink(&sink, this);
    }
    ~LogSilencer() {
        log_remove_sink(&sink, this);
        log_set_stdout_enabled(true);
    }
    static void sink(LogLevel, const char* line, void* user) {
        static_cast<LogSilencer*>(user)->lines.emplace_back(line);
    }
    bool contains(const char* needle) const {
        for (const auto& l : lines) {
            if (l.find(needle) != std::string::npos) return true;
        }
        return false;
    }
};

}  // namespace

TEST_CASE("builder emits gbsp brushes with flagged axial bevels and exact bounds") {
    CollisionBuilder b;
    CHECK(b.add_box(Vec3(0, 0, 0), Vec3(64, 32, 16)) == 0);
    CHECK(b.add_yawed_box(Vec3(200, 0, 0), Vec3(32, 16, 8), 30.0f) == 1);
    CHECK(b.add_ramp(Vec3(-200, 0, 0), Vec2(128, 64), RampDir::NegX, 30.0f) == 2);
    CHECK(add_octahedron(b, Vec3(0, 300, 0), 50.0f) == 3);
    const CollisionData& d = b.data();
    REQUIRE(d.models.size() == 1);
    REQUIRE(d.brushes.size() == 4);
    CHECK(d.models[0].first_brush == 0);
    CHECK(d.models[0].num_brushes == 4);
    CHECK(d.models[0].head_node == -1);

    // Box: six authored axial sides, no bevels.
    CHECK(d.brushes[0].num_sides == 6);
    CHECK(bevel_count(d, 0) == 0);
    CHECK(d.brushes[0].mins[0] == 0.0f);
    CHECK(d.brushes[0].maxs[0] == 64.0f);
    CHECK(d.brushes[0].maxs[2] == 16.0f);
    CHECK(d.brushes[0].contents == gbsp::kContentsSolid);
    // Yawed box: four vertical faces are non-axial -> four axial bevels.
    CHECK(bevel_count(d, 1) == 4);
    // Ramp: the sloped top replaces +z -> one bevel (+z at the high edge).
    CHECK(bevel_count(d, 2) == 1);
    CHECK(d.brushes[2].maxs[2] >= 128.0f * std::tan(30.0f * kDegToRad) - 1e-3f);
    // Octahedron: six vertex bevels.
    CHECK(bevel_count(d, 3) == 6);
    CHECK(approx(d.brushes[3].mins[1], 250.0f, 1e-3f));
    CHECK(approx(d.brushes[3].maxs[2], 50.0f, 1e-3f));

    // Plane types and indices.
    for (const gbsp::BrushSide& s : d.sides) REQUIRE(s.plane < d.planes.size());
    for (const gbsp::Plane& p : d.planes) {
        const f32 len = std::sqrt(p.normal[0] * p.normal[0] + p.normal[1] * p.normal[1] + p.normal[2] * p.normal[2]);
        CHECK(approx(len, 1.0f, 1e-6f));
        // type 0/1/2 only for exactly +X/+Y/+Z (gbsp.h), negative axial normals are 3.
        const bool positive_axial = p.normal[0] == 1.0f || p.normal[1] == 1.0f || p.normal[2] == 1.0f;
        CHECK((p.type < 3) == positive_axial);
        if (p.type < 3) CHECK(p.normal[p.type] == 1.0f);
    }
    // Bounds of every brush enclose its vertices and are tight.
    const auto refs = reference_brushes(d);
    for (usize i = 0; i < refs.size(); ++i) {
        Bounds vb;
        for (const D3& v : refs[i].verts)
            vb.add_point(Vec3(static_cast<f32>(v.x), static_cast<f32>(v.y), static_cast<f32>(v.z)));
        for (int k = 0; k < 3; ++k) {
            CHECK(d.brushes[i].mins[k] <= vb.mins[static_cast<usize>(k)] + 1e-3f);
            CHECK(d.brushes[i].maxs[k] >= vb.maxs[static_cast<usize>(k)] - 1e-3f);
            CHECK(approx(d.brushes[i].mins[k], vb.mins[static_cast<usize>(k)], 1e-2f));
        }
    }
}

TEST_CASE("builder models, plane sharing and invalid shapes") {
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, 0), Vec3(10, 10, 10));
    const u32 m1 = b.begin_model(Vec3(1, 2, 3));
    CHECK(b.in_model());
    CHECK(b.add_box(Vec3(20, 0, 0), Vec3(30, 10, 10), gbsp::kContentsTrigger) == 0);
    CHECK(b.add_box(Vec3(40, 0, 0), Vec3(50, 10, 10), gbsp::kContentsTrigger) == 1);
    CHECK(b.end_model() == m1);
    CHECK_FALSE(b.in_model());
    // World brushes added after a model still come first in the output.
    CHECK(b.add_box(Vec3(0, 20, 0), Vec3(10, 30, 10)) == 1);
    CHECK(b.model_count() == 2);
    CHECK(b.brush_count() == 4);
    CHECK(b.global_brush_index(1, 1) == 3);
    const CollisionData& d = b.data();
    REQUIRE(d.models.size() == 2);
    CHECK(d.models[0].first_brush == 0);
    CHECK(d.models[0].num_brushes == 2);
    CHECK(d.models[1].first_brush == 2);
    CHECK(d.models[1].num_brushes == 2);
    CHECK(d.models[1].origin[0] == 1.0f);
    CHECK(d.models[1].origin[2] == 3.0f);
    CHECK(d.models[1].mins[0] == 20.0f);
    CHECK(d.models[1].maxs[0] == 50.0f);
    CHECK(d.brushes[3].contents == gbsp::kContentsTrigger);
    // Coplanar sides share planes: all four boxes have z = 0 / z = 10 faces.
    CHECK(d.planes.size() < d.sides.size());

    // Invalid shapes.
    CHECK(b.add_box(Vec3(0, 0, 0), Vec3(0, 10, 10)) == -1);
    CHECK(b.add_box(Vec3(5, 0, 0), Vec3(0, 10, 10)) == -1);
    CHECK(b.add_box(Vec3(std::nanf(""), 0, 0), Vec3(1, 1, 1)) == -1);
    CHECK(b.add_ramp(Vec3(), Vec2(10, 10), RampDir::PosX, 90.0f) == -1);
    CHECK(b.add_ramp(Vec3(), Vec2(10, 10), RampDir::PosX, 0.0f) == -1);
    CHECK(b.add_wedge(Vec3(), Vec2(10, 10), RampDir::PosY, 5.0f, 2.0f) == -1);
    CHECK(b.add_stairs(Vec3(), RampDir::PosX, 0, 16, 16, 64) == -1);
    const Plane open[3] = {Plane(Vec3(1, 0, 0), 10), Plane(Vec3(0, 1, 0), 10), Plane(Vec3(0, 0, 1), 10)};
    CHECK(b.add_convex(Span<const Plane>(open, 3)) == -1);  // unbounded
    const Plane flat[6] = {Plane(Vec3(1, 0, 0), 10), Plane(Vec3(-1, 0, 0), 0), Plane(Vec3(0, 1, 0), 10),
                           Plane(Vec3(0, -1, 0), 0), Plane(Vec3(0, 0, 1), 5),  Plane(Vec3(0, 0, -1), -5)};
    CHECK(b.add_convex(Span<const Plane>(flat, 6)) == -1);  // zero thickness
    const Plane empty[2] = {Plane(Vec3(1, 0, 0), 0), Plane(Vec3(-1, 0, 0), -10)};
    CHECK(b.add_convex(Span<const Plane>(empty, 2)) == -1);
    // Non-unit normals are normalised.
    const Plane scaled[6] = {Plane(Vec3(2, 0, 0), 20), Plane(Vec3(-2, 0, 0), 0), Plane(Vec3(0, 3, 0), 30),
                             Plane(Vec3(0, -3, 0), 0), Plane(Vec3(0, 0, 4), 40), Plane(Vec3(0, 0, -4), 0)};
    CHECK(b.add_convex(Span<const Plane>(scaled, 6)) >= 0);
    const CollisionData& d2 = b.data();
    CHECK(d2.brushes[2].maxs[0] == 10.0f);
    // clear() resets to an empty world.
    b.clear();
    CHECK(b.model_count() == 1);
    CHECK(b.brush_count() == 0);
    CHECK(b.data().brushes.empty());
}

TEST_CASE("build rejects corrupt data and leaves the world empty") {
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, 0), Vec3(64, 64, 64));
    b.add_yawed_box(Vec3(200, 0, 0), Vec3(32, 16, 8), 30.0f);
    b.begin_model();
    b.add_box(Vec3(300, 0, 0), Vec3(310, 64, 64));
    b.end_model();
    CollisionWorld w;
    LogSilencer silence;

    SUBCASE("model brush range overflow") {
        DataCopy c(b);
        c.models[1].first_brush = 0xFFFFFFF0u;
        c.models[1].num_brushes = 0x20u;
        const Status st = w.build(c.view());
        CHECK_FALSE(st.ok());
        CHECK(st.code() == ErrorCode::Corrupt);
        CHECK_FALSE(w.built());
        CHECK(w.model_count() == 0);
    }
    SUBCASE("brush side range out of bounds") {
        DataCopy c(b);
        c.brushes[1].num_sides = 1000;
        CHECK(w.build(c.view()).code() == ErrorCode::Corrupt);
    }
    SUBCASE("side plane index out of bounds") {
        DataCopy c(b);
        c.sides[3].plane = static_cast<u32>(c.planes.size());
        CHECK(w.build(c.view()).code() == ErrorCode::Corrupt);
    }
    SUBCASE("non-finite or zero plane") {
        DataCopy c(b);
        c.planes[0].normal[1] = std::nanf("");
        CHECK(w.build(c.view()).code() == ErrorCode::Corrupt);
        DataCopy z(b);
        z.planes[0].normal[0] = z.planes[0].normal[1] = z.planes[0].normal[2] = 0.0f;
        CHECK(w.build(z.view()).code() == ErrorCode::Corrupt);
        DataCopy inf(b);
        inf.planes[0].dist = INFINITY;
        CHECK(w.build(inf.view()).code() == ErrorCode::Corrupt);
    }
    SUBCASE("non-finite model origin") {
        DataCopy c(b);
        c.models[1].origin[0] = INFINITY;
        CHECK(w.build(c.view()).code() == ErrorCode::Corrupt);
    }
    SUBCASE("a failed build after a good one clears the world") {
        REQUIRE(w.build(b.data()).ok());
        CHECK(w.built());
        DataCopy c(b);
        c.sides[0].plane = 0xFFFFFFFFu;
        CHECK_FALSE(w.build(c.view()).ok());
        CHECK_FALSE(w.built());
        CHECK_FALSE(w.trace(Vec3(-10, 32, 32), Vec3(100, 32, 32), kZero, kZero, ~0u).hit());
    }
}

TEST_CASE("build drops unusable brushes but keeps the rest") {
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, 0), Vec3(64, 64, 64));
    b.add_box(Vec3(100, 0, 0), Vec3(164, 64, 64));
    b.add_box(Vec3(200, 0, 0), Vec3(264, 64, 64));
    DataCopy c(b);
    c.brushes[0].contents = 0;  // never participates
    // Brush 1 becomes open: drop its -x side (num_sides 5, skipping the first).
    c.brushes[1].first_side += 1;
    c.brushes[1].num_sides = 5;
    // Wrong stored bounds are ignored (recomputed from the planes).
    c.brushes[2].mins[0] = 1000.0f;
    c.brushes[2].maxs[0] = 1001.0f;
    LogSilencer silence;
    CollisionWorld w;
    REQUIRE(w.build(c.view()).ok());
    CHECK(w.stats().brushes == 1);
    CHECK(w.stats().dropped_brushes == 2);
    const TraceResult tr = w.trace(Vec3(-10, 32, 32), Vec3(300, 32, 32), kZero, kZero, ~0u);
    REQUIRE(tr.hit());
    CHECK(tr.brush == 2);
    CHECK(approx(tr.end_pos.x, 200.0f - kEps, 1e-4f));
}

TEST_CASE("build with no models treats every brush as the world") {
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, 0), Vec3(64, 64, 64));
    CollisionData d = b.data();
    d.models = Span<const gbsp::Model>();
    CollisionWorld w;
    REQUIRE(w.build(d).ok());
    CHECK(w.model_count() == 1);
    const TraceResult tr = w.trace(Vec3(-10, 32, 32), Vec3(100, 32, 32), kZero, kZero, ~0u);
    CHECK(tr.hit());
    CHECK(tr.model == 0);
    // Completely empty data.
    REQUIRE(w.build(CollisionData{}).ok());
    CHECK_FALSE(w.trace(Vec3(-10, 32, 32), Vec3(100, 32, 32), kZero, kZero, ~0u).hit());
}

TEST_CASE("fuzz: random corruption never crashes build or queries") {
    CollisionBuilder b;
    Rng rng(777);
    build_random_world(b, rng, 40, 200.0f);
    b.begin_model(Vec3(5, 5, 5));
    b.add_box(Vec3(0, 0, 0), Vec3(32, 32, 32));
    b.end_model();
    LogSilencer silence;
    int ok_builds = 0;
    for (int iter = 0; iter < 300; ++iter) {
        DataCopy c(b);
        const int mutations = rng.range_i32(1, 4);
        for (int m = 0; m < mutations; ++m) {
            // Pick a random byte of a random array and replace it.
            u8* base = nullptr;
            usize bytes = 0;
            switch (rng.range_i32(0, 3)) {
                case 0:
                    base = reinterpret_cast<u8*>(c.planes.data());
                    bytes = c.planes.size() * sizeof(gbsp::Plane);
                    break;
                case 1:
                    base = reinterpret_cast<u8*>(c.brushes.data());
                    bytes = c.brushes.size() * sizeof(gbsp::Brush);
                    break;
                case 2:
                    base = reinterpret_cast<u8*>(c.sides.data());
                    bytes = c.sides.size() * sizeof(gbsp::BrushSide);
                    break;
                default:
                    base = reinterpret_cast<u8*>(c.models.data());
                    bytes = c.models.size() * sizeof(gbsp::Model);
                    break;
            }
            if (bytes == 0) continue;
            base[rng.next_u32() % bytes] = static_cast<u8>(rng.next_u32());
        }
        CollisionWorld w;
        if (!w.build(c.view()).ok()) {
            CHECK_FALSE(w.built());
            continue;
        }
        ++ok_builds;
        for (int q = 0; q < 50; ++q) {
            const Vec3 s = random_point(rng, 300, -50, 200);
            const Vec3 e = random_point(rng, 300, -50, 200);
            const TraceResult tr = w.trace(s, e, kPlayerMins, kPlayerMaxs, ~0u);
            CHECK(tr.fraction >= 0.0f);
            CHECK(tr.fraction <= 1.0f);
            (void)w.point_contents(s);
            (void)w.box_contents(s - Vec3(8), s + Vec3(8));
        }
    }
    CHECK(ok_builds > 0);
}

TEST_CASE("stats and the col_stats command") {
    CollisionBuilder b;
    b.add_box(Vec3(0, 0, 0), Vec3(64, 64, 64));
    add_octahedron(b, Vec3(200, 0, 0), 40.0f);
    b.begin_model();
    b.add_box(Vec3(300, 0, 0), Vec3(310, 64, 64));
    b.end_model();
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    const CollisionStats s = w.stats();
    CHECK(s.models == 2);
    CHECK(s.brushes == 3);
    CHECK(s.nodes >= 2);
    CHECK(s.edge_bevels_added == 12);  // one (1,1,0)-type bevel per octahedron edge
    CHECK(s.bevel_planes == 6 + 12);
    CHECK(s.planes == 6 + 8 + 6 + 12 + 6);
    CHECK(s.memory_bytes > 0);
    CHECK(s.dropped_brushes == 0);

    LogSilencer capture;
    cmd_execute_string("col_stats");
    CHECK(capture.contains("3 brushes"));
    CHECK(capture.contains("2 models"));
    w.clear();
    capture.lines.clear();
    cmd_execute_string("col_stats");
    bool listed = false;
    for (const auto& l : capture.lines) listed |= l.find("3 brushes") != std::string::npos;
    CHECK_FALSE(listed);
}
