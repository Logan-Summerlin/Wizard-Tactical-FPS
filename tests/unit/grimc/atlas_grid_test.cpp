// grimc: lightmap atlas packing and the light grid builder.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "engine/core/rng.h"
#include "tools/grimc/light_grid.h"
#include "tools/grimc/lightmap_atlas.h"

using namespace grimc;
namespace gb = grim::gbsp;

namespace {

LightGridCallbacks scene(bool (*point_solid)(DVec3)) {
    LightGridCallbacks cb;
    cb.point_solid = point_solid;
    // A wall over x = [256, 288] blocks the light.
    cb.blocked = [](DVec3 a, DVec3 b) { return (a.x < 256) != (b.x < 256) || (a.x > 288) != (b.x > 288); };
    cb.sees_sky = [](DVec3, DVec3) { return false; };
    cb.surface_light = [](DVec3, DVec3, DVec3* rgb) {
        *rgb = DVec3(40, 40, 40);
        return true;
    };
    return cb;
}

LightGridParams over(DVec3 mins, DVec3 maxs) {
    LightGridParams params;
    params.world_bounds.add(mins);
    params.world_bounds.add(maxs);
    params.threads = 2;
    return params;
}

}  // namespace

TEST_CASE("atlas: the packer fills the lowest and leftmost place") {
    SkylinePacker p(64, 64);
    u32 x = 0, y = 0;
    const struct {
        u32 w, h, x, y;
    } blocks[] = {{32, 16, 0, 0}, {32, 16, 32, 0}, {64, 8, 0, 16}};
    for (const auto& b : blocks) {
        REQUIRE(p.insert(b.w, b.h, &x, &y));
        CHECK(x == b.x);
        CHECK(y == b.y);
    }
    CHECK(p.used_height() == 24);
    CHECK_FALSE(p.insert(65, 1, &x, &y));
    CHECK_FALSE(p.insert(1, 100, &x, &y));
}

TEST_CASE("atlas: blocks never overlap, keep their borders and split static from dynamic") {
    grim::Rng rng(31337);
    std::vector<AtlasRequest> requests = {{254, 3, false}};  // exactly as wide as a page with its border
    for (int i = 0; i < 1500; ++i) {
        requests.push_back(
            {static_cast<u32>(rng.range_i32(1, 40)), static_cast<u32>(rng.range_i32(1, 40)), rng.range_i32(0, 3) == 0});
    }
    std::vector<AtlasPage> pages;
    const std::vector<AtlasPlacement> placed = pack_lightmaps(requests, 256, &pages);
    REQUIRE(placed.size() == requests.size());
    CHECK(std::any_of(pages.begin(), pages.end(), [](const AtlasPage& p) { return p.dynamic; }));
    CHECK_FALSE(std::all_of(pages.begin(), pages.end(), [](const AtlasPage& p) { return p.dynamic; }));
    for (const AtlasPage& p : pages) {
        CHECK(p.width <= 256);
        CHECK(p.height <= 256);
        CHECK(p.width % 16 == 0);
        CHECK(p.height % 16 == 0);
    }
    std::vector<std::vector<u8>> used(pages.size(), std::vector<u8>(256 * 256, 0));
    int overlaps = 0;
    for (size_t i = 0; i < requests.size(); ++i) {
        REQUIRE(placed[i].page >= 0);
        const AtlasPage& page = pages[static_cast<size_t>(placed[i].page)];
        CHECK(page.dynamic == requests[i].dynamic);
        REQUIRE(placed[i].x >= kAtlasBorder);
        REQUIRE(placed[i].y >= kAtlasBorder);
        const u32 x1 = placed[i].x + requests[i].width + kAtlasBorder;
        const u32 y1 = placed[i].y + requests[i].height + kAtlasBorder;
        REQUIRE(x1 <= page.width);
        REQUIRE(y1 <= page.height);
        for (u32 y = placed[i].y - kAtlasBorder; y < y1; ++y) {
            for (u32 x = placed[i].x - kAtlasBorder; x < x1; ++x) {
                overlaps += used[static_cast<size_t>(placed[i].page)][y * 256 + x]++ ? 1 : 0;
            }
        }
    }
    CHECK(overlaps == 0);

    const std::vector<AtlasPlacement> again = pack_lightmaps(requests, 256, &pages);  // deterministic
    CHECK(std::equal(placed.begin(), placed.end(), again.begin(), [](const AtlasPlacement& a, const AtlasPlacement& b) {
        return a.page == b.page && a.x == b.x && a.y == b.y;
    }));
    CHECK_THROWS_AS(pack_lightmaps({AtlasRequest{255, 4, false}}, 256, &pages), Error);
    CHECK(pack_lightmaps({}, 256, &pages).empty());
    CHECK(pages.empty());
}

TEST_CASE("light grid: falloff formulas and direction encoding") {
    const struct {
        int delay;  // the falloff formula of the ericw-tools
        double wait, falloff, distance, expected;
    } cases[] = {
        {0, 1, 0, 100, 200}, {0, 1, 0, 400, 0},    {0, 0.5, 0, 400, 100}, {0, 0.5, 600, 300, 150}, {1, 1, 0, 256, 150},
        {2, 1, 0, 256, 75},  {3, 1, 0, 5000, 300}, {4, 1, 0, 10, 0},      {5, 1, 0, 128, 75},
    };
    for (const auto& c : cases) {
        CAPTURE(c.delay);
        CAPTURE(c.distance);
        GridLight l;
        l.light = 300;
        l.delay = c.delay;
        l.wait = c.wait;
        l.falloff = c.falloff;
        CHECK(light_value_at(l, c.distance) == doctest::Approx(c.expected));
    }
    u8 lat, lon;
    encode_grid_direction(DVec3(0, 0, 1), &lat, &lon);
    CHECK(lat == 0);
    encode_grid_direction(DVec3(0, 0, -1), &lat, &lon);
    CHECK(lat == 255);
    encode_grid_direction(DVec3(1, 0, 0), &lat, &lon);
    CHECK(lat == 128);
    CHECK(lon == 128);
    encode_grid_direction(DVec3(-1, 0, 0), &lat, &lon);
    CHECK((lon == 0 || lon == 255));
}

TEST_CASE("light grid: a room with a light and a wall that shadows its far half") {
    LightGridParams params = over(DVec3(0, 0, -128), DVec3(512, 512, 256));
    GridLight light;
    light.origin = DVec3(128, 256, 192);
    light.light = 400;
    params.lights.push_back(light);
    params.min_light = DVec3(16, 16, 16);
    const LightGridResult g =
        build_light_grid(params, scene([](DVec3 p) { return p.z < 0 || (p.x >= 256 && p.x <= 288); }));
    CHECK(g.header.dims[0] == 8);
    CHECK(g.header.dims[1] == 8);
    CHECK(g.header.dims[2] == 3);
    CHECK(g.header.origin[0] == doctest::Approx(32.0f));
    CHECK(g.header.origin[2] == doctest::Approx(-64.0f));
    REQUIRE(g.cells.size() == 8u * 8u * 3u);
    const auto cell = [&](u32 x, u32 y, u32 z) { return g.cells[x + 8 * (y + 8 * z)]; };
    const gb::LightGridCell solid = cell(0, 0, 0);  // the layer below the floor
    const gb::LightGridCell zero{};
    CHECK(std::memcmp(&solid, &zero, sizeof(zero)) == 0);
    CHECK(g.solid_cells >= 64);
    CHECK(g.nudged_cells > 0);  // a cell centred in the wall is sampled at an open point
    const gb::LightGridCell near = cell(1, 3, 1), far = cell(0, 0, 1), shadow = cell(6, 4, 1);
    CHECK(near.directed[0] > far.directed[0]);
    CHECK(near.ambient[0] == 20);  // the larger of the floor, 16, and half of the bounced 40
    CHECK(shadow.directed[0] == 0);
    CHECK(shadow.ambient[0] == 20);
}

TEST_CASE("light grid: the cells grow until the grid fits, also over bounds of the whole float range") {
    const LightGridCallbacks solid = scene([](DVec3) { return true; });
    for (const LightGridParams& params : {over(DVec3(0, 0, 0), DVec3(32768, 32768, 4096)),
                                          over(DVec3(-3.0e38, -1.0e38, -64.0), DVec3(3.0e38, 2.0e38, 64.0))}) {
        const LightGridResult g = build_light_grid(params, solid);
        const gb::LightGridHeader& h = g.header;
        CHECK(h.cell_size[0] > 64.0f);
        CHECK(g.cells.size() == size_t{h.dims[0]} * h.dims[1] * h.dims[2]);
        CHECK(g.cells.size() <= params.max_cells);
        CHECK(g.solid_cells == g.cells.size());
        for (int k = 0; k < 3; ++k) {
            CHECK(h.dims[k] >= 1u);
            CHECK(std::isfinite(h.cell_size[k]));
            CHECK(std::isfinite(h.origin[k]));
            const double extent = params.world_bounds.maxs[k] - params.world_bounds.mins[k];
            CHECK(static_cast<double>(h.cell_size[k]) * h.dims[k] >= extent * (1.0 - 1e-6));
        }
    }
}

TEST_CASE("light grid: sources from the source map") {
    const MapFile m = parse_map(R"(
{ "classname" "worldspawn" "_minlight" "32" "_minlight_color" "255 128 0" }
{ "classname" "light" "origin" "0 0 100" "light" "200" "_color" "255 0 0" }
{ "classname" "light" "origin" "0 0 100" "style" "1" }
{ "classname" "light" "origin" "0 0 100" "targetname" "switch" }
{ "classname" "light_spot" "origin" "10 20 30" "mangle" "0 -90 0" "_cone" "60" "_softangle" "20" }
{ "classname" "light_environment" "angle" "90" "pitch" "-45" "_light" "150" "_ambient" "50" }
)",
                                "lights.map");
    LightGridParams p;
    int skipped = 0;
    collect_grid_lights(m, &p, &skipped);
    CHECK(skipped == 2);  // the styled and the switched light
    REQUIRE(p.lights.size() == 2);
    CHECK(p.lights[0].color.x == 1.0);
    CHECK(p.lights[0].color.y == 0.0);
    CHECK(p.lights[0].light == 200);
    CHECK(p.lights[1].spot);
    CHECK(p.lights[1].spot_dir.z == doctest::Approx(-1.0));
    CHECK(p.lights[1].cone_outer_cos == doctest::Approx(std::sqrt(0.75)));  // half of the 60 degree cone
    CHECK(p.min_light.x == doctest::Approx(16.0));
    CHECK(p.min_light.y == doctest::Approx(16.0 * 128.0 / 255.0));
    CHECK(p.sun.enabled);
    CHECK(p.sun.intensity == 150);
    CHECK(p.sun.dome == 50);
    CHECK(p.sun.to_sun.y == doctest::Approx(-std::sqrt(0.5)));  // it shines toward +y and down
    CHECK(p.sun.to_sun.z == doctest::Approx(std::sqrt(0.5)));
}
