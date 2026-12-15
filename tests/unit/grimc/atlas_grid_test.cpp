// grimc: lightmap atlas packing and the light grid builder.
#include <doctest.h>

#include <algorithm>
#include <cmath>

#include "engine/core/rng.h"
#include "tools/grimc/light_grid.h"
#include "tools/grimc/lightmap_atlas.h"

using namespace grimc;
namespace gb = grim::gbsp;

TEST_CASE("atlas: skyline packer basics") {
    SkylinePacker p(64, 64);
    u32 x, y;
    REQUIRE(p.insert(32, 16, &x, &y));
    CHECK(x == 0);
    CHECK(y == 0);
    REQUIRE(p.insert(32, 16, &x, &y));
    CHECK(x == 32);
    CHECK(y == 0);
    REQUIRE(p.insert(64, 8, &x, &y));
    CHECK(y == 16);
    CHECK_FALSE(p.insert(65, 1, &x, &y));
    CHECK_FALSE(p.insert(1, 100, &x, &y));
    CHECK(p.used_height() == 24);
}

TEST_CASE("atlas: random blocks never overlap, keep borders and split static/dynamic") {
    grim::Rng rng(31337);
    std::vector<AtlasRequest> req;
    for (int i = 0; i < 1500; ++i) {
        AtlasRequest r;
        r.width = static_cast<u32>(rng.range_i32(1, 40));
        r.height = static_cast<u32>(rng.range_i32(1, 40));
        r.dynamic = rng.range_i32(0, 3) == 0;
        req.push_back(r);
    }
    req.push_back(AtlasRequest{254, 3, false});  // exactly page wide with its border
    std::vector<AtlasPage> pages;
    const std::vector<AtlasPlacement> pl = pack_lightmaps(req, 256, &pages);
    REQUIRE(pl.size() == req.size());
    CHECK(pages.size() >= 2);
    // Pages are uniform in kind; both kinds exist.
    bool any_static = false, any_dynamic = false;
    for (const AtlasPage& p : pages) {
        any_static = any_static || !p.dynamic;
        any_dynamic = any_dynamic || p.dynamic;
        CHECK(p.width <= 256);
        CHECK(p.height <= 256);
        CHECK(p.width % 16 == 0);
        CHECK(p.height % 16 == 0);
    }
    CHECK(any_static);
    CHECK(any_dynamic);
    // Rasterise padded rects per page: no overlap, inside the (shrunk) page.
    std::vector<std::vector<u8>> used(pages.size(), std::vector<u8>(256 * 256, 0));
    for (size_t i = 0; i < req.size(); ++i) {
        REQUIRE(pl[i].page >= 0);
        const AtlasPage& page = pages[static_cast<size_t>(pl[i].page)];
        CHECK(page.dynamic == req[i].dynamic);
        CHECK(pl[i].x >= kAtlasBorder);
        CHECK(pl[i].y >= kAtlasBorder);
        const u32 x0 = pl[i].x - kAtlasBorder, y0 = pl[i].y - kAtlasBorder;
        const u32 x1 = pl[i].x + req[i].width + kAtlasBorder, y1 = pl[i].y + req[i].height + kAtlasBorder;
        CHECK(x1 <= page.width);
        CHECK(y1 <= page.height);
        auto& grid = used[static_cast<size_t>(pl[i].page)];
        for (u32 y = y0; y < y1 && y < 256; ++y) {
            for (u32 x = x0; x < x1 && x < 256; ++x) {
                CHECK_MESSAGE(grid[y * 256 + x] == 0, "overlap at block " << i);
                grid[y * 256 + x] = 1;
            }
        }
    }
    // Deterministic.
    std::vector<AtlasPage> pages2;
    const std::vector<AtlasPlacement> pl2 = pack_lightmaps(req, 256, &pages2);
    for (size_t i = 0; i < pl.size(); ++i) {
        CHECK(pl[i].page == pl2[i].page);
        CHECK(pl[i].x == pl2[i].x);
        CHECK(pl[i].y == pl2[i].y);
    }
    // Too large for a page.
    CHECK_THROWS_AS(pack_lightmaps({AtlasRequest{255, 4, false}}, 256, &pages), Error);
    // Empty input.
    CHECK(pack_lightmaps({}, 256, &pages).empty());
    CHECK(pages.empty());
}

TEST_CASE("light grid: falloff formulas and direction encoding") {
    GridLight l;
    l.light = 300;
    l.wait = 1;
    CHECK(light_value_at(l, 100) == doctest::Approx(200));
    CHECK(light_value_at(l, 400) == 0);
    l.wait = 0.5;
    CHECK(light_value_at(l, 400) == doctest::Approx(100));
    l.falloff = 600;
    CHECK(light_value_at(l, 300) == doctest::Approx(150));
    l.falloff = 0;
    l.wait = 1;
    l.delay = 1;
    CHECK(light_value_at(l, 256) == doctest::Approx(150));
    l.delay = 2;
    CHECK(light_value_at(l, 256) == doctest::Approx(75));
    l.delay = 3;
    CHECK(light_value_at(l, 5000) == doctest::Approx(300));
    l.delay = 5;
    CHECK(light_value_at(l, 128) == doctest::Approx(75));
    l.delay = 4;
    CHECK(light_value_at(l, 10) == 0);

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

TEST_CASE("light grid: synthetic scene") {
    // A 512 x 512 x 256 open box; a light at (128, 256, 192) and a wall
    // (solid for x in [256, 288]) that shadows the far half. Points with
    // z < 0 are solid.
    LightGridParams params;
    params.world_bounds.add(DVec3(0, 0, -128));
    params.world_bounds.add(DVec3(512, 512, 256));
    params.threads = 2;
    GridLight light;
    light.origin = DVec3(128, 256, 192);
    light.light = 400;
    params.lights.push_back(light);
    params.min_light = DVec3(16, 16, 16);
    LightGridCallbacks cb;
    cb.point_solid = [](DVec3 p) { return p.z < 0 || (p.x >= 256 && p.x <= 288); };
    cb.blocked = [](DVec3 a, DVec3 b) { return (a.x < 256) != (b.x < 256) || (a.x > 288) != (b.x > 288); };
    cb.sees_sky = [](DVec3, DVec3) { return false; };
    cb.surface_light = [](DVec3, DVec3, DVec3* rgb) {
        *rgb = DVec3(40, 40, 40);
        return true;
    };
    const LightGridResult g = build_light_grid(params, cb);
    CHECK(g.header.dims[0] == 8);
    CHECK(g.header.dims[1] == 8);
    CHECK(g.header.dims[2] == 3);
    CHECK(g.header.origin[0] == doctest::Approx(32.0f));
    CHECK(g.header.origin[2] == doctest::Approx(-64.0f));
    REQUIRE(g.cells.size() == 8u * 8u * 3u);
    auto cell = [&](u32 x, u32 y, u32 z) { return g.cells[x + 8 * (y + 8 * z)]; };
    auto is_zero = [](const gb::LightGridCell& c) {
        return (c.ambient[0] | c.ambient[1] | c.ambient[2] | c.directed[0] | c.directed[1] | c.directed[2] | c.dir_lat |
                c.dir_lon) == 0;
    };
    // z = 0 layer (centre z = -64) is solid; nudging cannot escape (cell half height 64 > 0.45 * 128? no: -64 + 57.6 < 0).
    CHECK(is_zero(cell(0, 0, 0)));
    CHECK(g.solid_cells >= 64);
    // Lit side: directed light decreases with distance and points at the light.
    const gb::LightGridCell near = cell(1, 3, 1);  // centre (96, 224, 64)
    const gb::LightGridCell far = cell(0, 0, 1);   // centre (32, 32, 64)
    CHECK(near.directed[0] > far.directed[0]);
    CHECK(near.directed[0] > 0);
    // Ambient = max(floor 16, 0.5 * 40 bounce) = 20.
    CHECK(near.ambient[0] == 20);
    // Shadowed side: no direct light, ambient only.
    const gb::LightGridCell shadow = cell(6, 4, 1);
    CHECK(shadow.directed[0] == 0);
    CHECK(shadow.ambient[0] == 20);
    // Cell straddling the wall (x centre 288 is solid) is nudged to an open point.
    CHECK(g.nudged_cells > 0);

    // Size clamp: a huge world gets bigger cells.
    LightGridParams big = params;
    big.world_bounds = DBounds();
    big.world_bounds.add(DVec3(0, 0, 0));
    big.world_bounds.add(DVec3(32768, 32768, 4096));
    big.lights.clear();
    LightGridCallbacks all_solid = cb;
    all_solid.point_solid = [](DVec3) { return true; };
    const LightGridResult bg = build_light_grid(big, all_solid);
    CHECK(bg.cells.size() <= big.max_cells);
    CHECK(bg.header.cell_size[0] > 64.0f);
    CHECK(bg.solid_cells == bg.cells.size());
}

TEST_CASE("light grid: sources from the source map") {
    const char* text = R"({
"classname" "worldspawn"
"_minlight" "32"
"_minlight_color" "255 128 0"
}
{
"classname" "light"
"origin" "0 0 100"
"light" "200"
"_color" "255 0 0"
}
{
"classname" "light"
"origin" "0 0 100"
"style" "1"
}
{
"classname" "light"
"origin" "0 0 100"
"targetname" "switch"
}
{
"classname" "light_spot"
"origin" "10 20 30"
"mangle" "0 -90 0"
"_cone" "60"
"_softangle" "20"
}
{
"classname" "light_environment"
"angle" "90"
"pitch" "-45"
"_light" "150"
"_ambient" "50"
}
)";
    const MapFile m = parse_map(text, "lights.map");
    LightGridParams p;
    int skipped = 0;
    collect_grid_lights(m, &p, &skipped);
    CHECK(skipped == 2);
    REQUIRE(p.lights.size() == 2);
    CHECK(p.lights[0].color.x == 1.0);
    CHECK(p.lights[0].color.y == 0.0);
    CHECK(p.lights[0].light == 200);
    CHECK(p.lights[1].spot);
    CHECK(p.lights[1].spot_dir.z == doctest::Approx(-1.0));
    CHECK(p.lights[1].cone_outer_cos == doctest::Approx(std::cos(30.0 * 3.14159265358979 / 180.0)));
    CHECK(p.min_light.x == doctest::Approx(16.0));
    CHECK(p.min_light.y == doctest::Approx(16.0 * 128.0 / 255.0));
    CHECK(p.sun.enabled);
    CHECK(p.sun.intensity == 150);
    CHECK(p.sun.dome == 50);
    // Sun shining toward +y and down: the direction toward it is -y and up.
    CHECK(p.sun.to_sun.y == doctest::Approx(-std::sqrt(0.5)));
    CHECK(p.sun.to_sun.z == doctest::Approx(std::sqrt(0.5)));
}
