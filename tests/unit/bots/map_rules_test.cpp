// SPELLSTRIKE's map rules (game/server/map_rules.h): the limits, the report lines, route timing with a timed
// portcullis, each rule on small baked maps, and every Sunder map, shipped or for tests, when its compiled .gbsp is
// available.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>

#include "bot_test_util.h"
#include "game/server/bot.h"
#include "game/server/map_rules.h"
#include "game/shared/route.h"

using namespace game;
using btest::MapBuilder;
using btest::Vec3;
using btest::with_navmesh;
using doctest::Approx;
namespace gb = grim::gbsp;

namespace {

std::vector<std::string> report_lines(const MapRulesReport& r, const char* map = "test") {
    std::vector<std::string> lines;
    map_rules_write(
        r, map, [](const char* line, void* user) { static_cast<std::vector<std::string>*>(user)->emplace_back(line); },
        &lines);
    return lines;
}

const MapRuleCheck& check(const MapRulesReport& r, const char* key) {
    const MapRuleCheck* c = r.find(key);
    REQUIRE_MESSAGE(c, key);
    return *c;
}

MapRulesReport check_map(const std::vector<u8>& bytes, const MapRuleLimits& lim = MapRuleLimits{}) {
    const auto w = stest::make_world(bytes);
    REQUIRE(w->nav().loaded());
    return map_rules_check(*w, lim);
}

constexpr f32 kHeight = 384.0f;

// ---- The spawn-sight map ----
//   x -1400                 -400        400                   1400
//   +--------------------------+  door  +----------------------+
//   | Covenant  zone |x<-900   |   (N)  |           Wardens    |
//   |  spawns x -1200          W        E          spawns 1200 |
//   |                       [window]    |                      |
//   +--------------------------+--------+ door (S) ------------+
//
// Wall W has a door at its north end, wall E at its south end: no straight line joins the zones. What fills the window
// in wall W (y -400..-100, z 40..200) decides whether a Covenant spawn sees the middle.
enum class Window { Wall, FuncWall, NamedDoor, TouchDoor, Portcullis, Grating, Open };

constexpr f32 kRoomX = 1400.0f, kRoomY = 1024.0f;
constexpr f32 kWallX = 400.0f, kDoorFrom = 768.0f;

void add_spawn_sight_entities(MapBuilder& b) {
    const Vec3 zone(kRoomX - 900.0f, 2 * kRoomY, 128);
    b.entity("func_buyzone",
             b.model_box(Vec3(-kRoomX, -kRoomY, 0), Vec3(-kRoomX, -kRoomY, 0) + zone, gb::kContentsBuyZone), "team 1");
    b.entity("func_buyzone", b.model_box(Vec3(900, -kRoomY, 0), Vec3(900, -kRoomY, 0) + zone, gb::kContentsBuyZone),
             "team 2");
    for (const f32 y : {400.0f, -400.0f}) {
        b.entity("func_nexus", b.model_box(Vec3(-128, y - 128, 0), Vec3(128, y + 128, 128), gb::kContentsNexus),
                 y > 0.0f ? "site A" : "site B");
    }
    for (const f32 y : {-400.0f, -200.0f, 0.0f, 200.0f, 400.0f}) {
        b.spawn(Vec3(-1200, y, 40), 0.0f, "info_player_covenant");
        b.spawn(Vec3(1200, y, 40), 0.0f, "info_player_warden");
    }
}

// The map's bytes with one alpha-tested face ('{' texture) on the west side of the box mins..maxs.
std::vector<u8> build_with_grating_face(MapBuilder& b, Vec3 mins, Vec3 maxs) {
    std::vector<gb::Plane> planes = b.col.planes();
    gb::Plane west{};
    west.normal[0] = -1.0f;
    west.dist = -mins.x;
    west.type = 3;
    planes.push_back(west);
    gb::Material mat{};
    std::snprintf(mat.name, sizeof(mat.name), "{grate1");
    mat.width = mat.height = 64;
    mat.flags = gb::kMatAlphaTest;
    gb::Face face{};
    face.plane = static_cast<u32>(planes.size() - 1);
    face.flags = gb::kFaceAlphaTest | gb::kFaceNoLight;
    face.lm_page = -1;
    for (u8& s : face.styles) s = gb::kStyleUnused;
    const f32 face_mins[3] = {mins.x, mins.y, mins.z}, face_maxs[3] = {mins.x, maxs.y, maxs.z};
    for (int i = 0; i < 3; ++i) {
        face.mins[i] = face_mins[i];
        face.maxs[i] = face_maxs[i];
    }
    std::vector<gb::Model> models = b.col.models();
    models[0].first_face = 0;
    models[0].num_faces = 1;
    grim::GbspWriter w;
    w.set_source("spawn_sight_test", 0x5157);
    w.set_entities(b.ents);
    w.set_planes(grim::Span<const gb::Plane>(planes.data(), planes.size()));
    w.set_brushes(b.col.brushes());
    w.set_brush_sides(b.col.sides());
    w.set_models(grim::Span<const gb::Model>(models.data(), models.size()));
    w.set_materials(grim::Span<const gb::Material>(&mat, 1));
    w.set_faces(grim::Span<const gb::Face>(&face, 1));
    grim::Array<u8> out(grim::MemTag::Tools);
    REQUIRE(w.write(out).ok());
    return std::vector<u8>(out.data(), out.data() + out.size());
}

std::vector<u8> spawn_sight_map(Window window, bool walls = true) {
    MapBuilder b;
    b.room(Vec3(-kRoomX, -kRoomY, 0), Vec3(kRoomX, kRoomY, kHeight));
    // The window: a sill too high to step over, a lintel above; eyes (64 u) look through it.
    const Vec3 lo(-kWallX - 16, -400, 40), hi(-kWallX + 16, -100, 200);
    if (walls) {
        b.world_box(Vec3(lo.x, -kRoomY, 0), Vec3(hi.x, lo.y, kHeight));
        b.world_box(Vec3(lo.x, hi.y, 0), Vec3(hi.x, kDoorFrom, kHeight));
        b.world_box(Vec3(kWallX - 16, -kDoorFrom, 0), Vec3(kWallX + 16, kRoomY, kHeight));
    }
    add_spawn_sight_entities(b);
    b.world_box(Vec3(lo.x, lo.y, 0), Vec3(hi.x, hi.y, lo.z));
    b.world_box(Vec3(lo.x, lo.y, hi.z), Vec3(hi.x, hi.y, kHeight));
    switch (window) {
        case Window::Wall: b.world_box(lo, hi); break;
        case Window::FuncWall: b.entity("func_wall", b.model_box(lo, hi)); break;
        case Window::NamedDoor: b.entity("func_door", b.model_box(lo, hi), "targetname vault; angle -1"); break;
        case Window::TouchDoor: b.entity("func_door", b.model_box(lo, hi), "angle -1"); break;
        case Window::Portcullis: b.entity("func_portcullis", b.model_box(lo, hi), "open_delay 20"); break;
        case Window::Grating: b.world_box(lo, hi); return with_navmesh(build_with_grating_face(b, lo, hi));
        case Window::Open: break;
    }
    return with_navmesh(b.build());
}

// A room `sx` x `sy` (centred) with the bots' Sunder entities (spawns at x +-1800).
std::vector<u8> open_room(f32 sx, f32 sy) {
    MapBuilder b;
    b.room(Vec3(-sx * 0.5f, -sy * 0.5f, 0), Vec3(sx * 0.5f, sy * 0.5f, kHeight));
    btest::add_sunder_entities(b);
    return with_navmesh(b.build());
}

// The bots' room cut in two halves by a wall along x = 0 with a 160-unit door at each y of `doors`, each behind a
// screen on either side when `screens`.
std::vector<u8> halves_map(std::initializer_list<f32> doors, bool screens) {
    MapBuilder b = btest::sunder_room();
    f32 from = -1024.0f;
    for (const f32 y : doors) {
        b.world_box(Vec3(-16, from, 0), Vec3(16, y - 80, kHeight));
        from = y + 80;
        if (!screens) continue;
        for (const f32 x : {-300.0f, 300.0f}) b.world_box(Vec3(x - 8, y - 220, 0), Vec3(x + 8, y + 220, kHeight));
    }
    b.world_box(Vec3(-16, from, 0), Vec3(16, 1024, kHeight));
    btest::add_sunder_entities(b);
    return with_navmesh(b.build());
}

}  // namespace

TEST_CASE("map rules: the limits") {
    const MapRuleLimits lim;
    struct Band {
        MapRuleBand band;
        f32 lo, hi;
    };
    for (const Band& b : {Band{lim.covenant, 12, 18}, Band{lim.contact, 7, 10}, Band{lim.engagement_areas, 3, 5}}) {
        CHECK(b.band.lo == b.lo);
        CHECK(b.band.hi == b.hi);
    }
    CHECK(lim.warden.lo == 5.0f);
    CHECK(lim.rotation.hi == 14.0f);
    CHECK(lim.mid_lead.lo == 0.0f);
    CHECK(lim.min_early_areas == 2);
    CHECK(lim.contact_window_seconds == 15.0f);
    CHECK(lim.max_sightline == 2800.0f);
    CHECK(lim.run_speed * lim.bhop_cap == Approx(288.0f));
    CHECK(lim.envelope_long.lo == 2800.0f);
    CHECK(lim.envelope_short.hi == 3500.0f);
}

TEST_CASE("map rules: the report lines") {
    MapRulesReport r;
    r.add("navmesh", 1.0f, 1.0f, 1.0f);
    CHECK(report_lines(r).back() == "map_rules: PASS");
    MapRuleCheck* bhop = r.add("mid_lead_bhop_s", 1.25f, 1.5f, kMapRuleNoLimit);
    REQUIRE(bhop);
    bhop->detail.assign("from (1 2 3) to (4 5 6)");
    r.add("covenant_to_a_s", 14.5f, MapRuleBand{12.0f, 18.0f});
    const std::vector<std::string> expected = {
        "map_rules: map gb_box",
        "map_rules: navmesh = 1 [1..1] PASS",
        "map_rules: mid_lead_bhop_s = 1.25 [1.5..inf] FAIL",
        "map_rules: mid_lead_bhop_s detail: from (1 2 3) to (4 5 6)",
        "map_rules: covenant_to_a_s = 14.5 [12..18] PASS",
        "map_rules: FAIL (1 rule(s))",
    };
    CHECK(report_lines(r, "gb_box") == expected);
}

TEST_CASE("map rules: a route waits at a timed gate until it lets a standing player through") {
    MapGate gate;
    gate.box = grim::Bounds(Vec3(-16, -100, 0), Vec3(16, 100, 200));
    const auto seconds = [&](f32 y, f32 open_seconds, u32 gates) {
        const Vec3 line[] = {Vec3(-480, y, 0), Vec3(480, y, 0)};
        gate.open_seconds = open_seconds;
        return map_route_seconds(line, 2, &gate, gates, 240.0f);
    };
    CHECK(seconds(0.0f, 5.0f, 1) == Approx(5.0f + 496.0f / 240.0f));  // waits, then the 496 units beyond it
    CHECK(seconds(0.0f, 5.0f, 0) == Approx(4.0f));
    CHECK(seconds(0.0f, 1.0f, 1) == Approx(4.0f));    // open on arrival
    CHECK(seconds(300.0f, 5.0f, 1) == Approx(4.0f));  // passes beside it
}

TEST_CASE("map rules: the checks of a small map, with the portcullis in the spawn door") {
    const auto w = stest::make_world(btest::gated_map());
    const MapRuleLimits lim;
    MapGate gates[kMaxMapGates];
    REQUIRE(map_rule_gates(*w, lim, gates, kMaxMapGates) == 1);
    CHECK(gates[0].open_seconds == Approx(btest::kGateDelay + lim.pass_height / btest::kGateSpeed));
    const MapRulesReport r = map_rules_check(*w, lim);
    for (const char* key :
         {"navmesh", "sites_on_navmesh", "spawns_connected", "spawns_outside_buy_zone", "a_plant_spot_hints",
          "b_plant_spot_hints", "a_plant_spots_outside_nexus", "a_warden_hold_hints", "b_covenant_post_plant_hints",
          "choke_hints", "sniper_spot_hints", "hints_off_navmesh", "hints_unreachable"}) {
        CHECK_MESSAGE(check(r, key).ok, key << " = " << check(r, key).value);
    }
    // Every Covenant route goes through the gate, no Warden route.
    const f32 to_a = check(r, "covenant_to_a_s").value;
    CHECK(to_a > gates[0].open_seconds);
    CHECK(to_a > w->nav().path_length(Vec3(-1800, 0, 0), btest::kNexusA) / lim.run_speed);
    CHECK(check(r, "wardens_to_a_s").value < to_a);
    // A 4096-unit room has sight lines past 2,400 units; the detail names their ends.
    CHECK(check(r, "longest_sightline_u").value > 2400.0f);
    CHECK(check(r, "longest_sightline_u").detail.view().starts_with("from ("));
}

TEST_CASE("map rules: spawn sight, zone to zone and to where the enemy is in the first 7 s") {
    // The dog-leg walls hide the zones from each other; without them the rule names a pair that sees.
    const MapRulesReport walled = check_map(spawn_sight_map(Window::Wall));
    CHECK(check(walled, "spawn_sight_buy_zones").ok);
    CHECK(check(walled, "spawn_sight_buy_zones").value == 0.0f);
    CHECK(check(walled, "spawn_sight_early_reach").ok);
    const MapRulesReport bare = check_map(spawn_sight_map(Window::Open, false));
    const MapRuleCheck& zones = check(bare, "spawn_sight_buy_zones");
    CHECK_FALSE(zones.ok);
    CHECK(zones.value > 100.0f);
    CHECK(zones.detail.view().starts_with("covenant ("));
    CHECK(zones.detail.view().find("sees wardens (") != std::string_view::npos);
    // Through the window a Covenant spawn sees the middle the Wardens reach through door E. See-through fillers count
    // as open; a door only the map can open counts as closed.
    struct Case {
        Window window;
        bool sees;
        const char* name;
    };
    for (const Case k :
         {Case{Window::Open, true, "nothing"}, Case{Window::FuncWall, true, "func_wall window"},
          Case{Window::Portcullis, true, "portcullis bars"}, Case{Window::TouchDoor, true, "door a player opens"},
          Case{Window::Grating, true, "alpha-tested grating"},
          Case{Window::NamedDoor, false, "door with a targetname"}}) {
        INFO(std::string(k.name));
        const MapRulesReport r = check_map(spawn_sight_map(k.window));
        const MapRuleCheck& early = check(r, "spawn_sight_early_reach");
        CHECK(early.ok == !k.sees);
        if (k.window == Window::Open) CHECK(check(r, "spawn_sight_buy_zones").ok);
        if (!k.sees) continue;
        CHECK(early.detail.view().starts_with("covenant spawn ("));
        CHECK(early.detail.view().find("wardens reach it in") != std::string_view::npos);
    }
    // MapSight itself: both fillers stop a spell, only the grating lets a look through.
    for (const Window win : {Window::Grating, Window::Wall}) {
        const auto w = stest::make_world(spawn_sight_map(win));
        const Vec3 a(-1000, -250, 64), b(0, -250, 64);
        CHECK(w->collision().trace(a, b, Vec3(), Vec3(), gb::kMaskShot).hit());
        CHECK(MapSight(*w).clear(a, b) == (win == Window::Grating));
    }
}

TEST_CASE("map rules: the Wardens' mid lead when both sides bunny-hop") {
    // The Wardens' way to the choke (x 1100) crosses a portcullis at x 1200 that opens 10 s after the freeze: they wait
    // at it at either speed, while the Covenant's 2,900 units shrink with speed.
    MapBuilder b = btest::sunder_room();
    b.world_box(Vec3(1192, -1024, 0), Vec3(1208, -64, kHeight));
    b.world_box(Vec3(1192, 64, 0), Vec3(1208, 1024, kHeight));
    b.entity("func_portcullis", b.model_box(Vec3(1192, -64, 0), Vec3(1208, 64, 160)), "open_delay 10; speed 144");
    btest::add_hint(b, btest::kHintChoke, 0, Vec3(1100, 0, 8));
    btest::add_sunder_entities(b);
    const MapRulesReport r = check_map(with_navmesh(b.build()));
    CHECK(check(r, "mid_lead_s").ok);
    CHECK(check(r, "mid_lead_s").value == Approx(1.0f).epsilon(0.25));
    const MapRuleCheck& hop = check(r, "mid_lead_bhop_s");
    CHECK_FALSE(hop.ok);
    CHECK(hop.value == Approx(-0.9f).epsilon(0.25));
    CHECK(hop.hi >= kMapRuleNoLimit);
}

TEST_CASE("map rules: first contact and the engagement areas of two rushes") {
    struct Case {
        const char* what;
        std::vector<u8> map;
        f32 areas, early_areas;
        bool areas_ok, early_ok, contact_ok;
    };
    const Case cases[] = {
        {"open room", open_room(4096, 2048), 1, 0, false, false, false},
        {"one door", halves_map({0.0f}, true), 1, 0, false, false, false},
        {"two doors", halves_map({-720.0f, 720.0f}, true), 2, 2, false, true, true},
        // A door on the straight way: contact there is earlier than the band.
        {"three doors", halves_map({-720.0f, 0.0f, 720.0f}, true), 3, 2, true, true, false},
    };
    f32 contact_two_doors = 0.0f;
    for (const Case& c : cases) {
        INFO(std::string(c.what));
        const MapRulesReport r = check_map(c.map);
        const MapRuleCheck& contact = check(r, "first_contact_s");
        const MapRuleCheck& areas = check(r, "engagement_areas");
        CHECK(contact.ok == c.contact_ok);
        CHECK(areas.value == c.areas);
        CHECK(areas.ok == c.areas_ok);
        CHECK(check(r, "early_engagement_areas").value == c.early_areas);
        CHECK(check(r, "early_engagement_areas").ok == c.early_ok);
        if (c.areas > 1) CHECK(areas.detail.view().find("; (") != std::string_view::npos);  // one place per area
        if (c.contact_ok) contact_two_doors = contact.value;
        if (c.contact_ok) CHECK(contact.detail.view().starts_with("covenant ("));
    }
    // Without the screens the same doors are seen through from afar.
    const MapRulesReport seen = check_map(halves_map({-720.0f, 720.0f}, false));
    CHECK(check(seen, "first_contact_s").value < contact_two_doors);
    CHECK_FALSE(check(seen, "first_contact_s").ok);
}

TEST_CASE("map rules: map_pace_write prints the places and the areas for the picture") {
    const auto w = stest::make_world(halves_map({-720.0f, 720.0f}, true));
    std::vector<std::string> lines;
    map_pace_write(
        *w, MapRuleLimits{},
        [](const char* line, void* user) { static_cast<std::vector<std::string>*>(user)->emplace_back(line); }, &lines);
    u32 places = 0, areas = 0, covenant_first = 0;
    for (const std::string& line : lines) {
        f32 a[10] = {};
        if (std::sscanf(line.c_str(), "map_pace: place %f %f %f covenant %f wardens %f", &a[0], &a[1], &a[2], &a[3],
                        &a[4]) == 5) {
            ++places;
            covenant_first += a[3] < a[4] ? 1u : 0u;
        }
        if (std::sscanf(line.c_str(), "map_pace: area %f %f %f contact %f from %f %f %f to %f %f %f", &a[0], &a[1],
                        &a[2], &a[3], &a[4], &a[5], &a[6], &a[7], &a[8], &a[9]) == 10) {
            ++areas;
            CHECK(std::fabs(std::fabs(a[1]) - 720.0f) < 200.0f);  // at a door
            CHECK(a[3] >= 7.0f);
        }
    }
    CHECK(places > 100);
    CHECK(areas == 2);
    CHECK(covenant_first > places / 3);
    CHECK(covenant_first < places * 2 / 3);
}

TEST_CASE("map rules: the way to a site through mid costs little") {
    const auto with_choke = [](Vec3 at) {
        MapBuilder b = btest::sunder_room();
        btest::add_sunder_entities(b);
        btest::add_hint(b, btest::kHintChoke, 0, at);
        return check_map(with_navmesh(b.build()));
    };
    const MapRulesReport middle = with_choke(Vec3(0, 0, 8));
    CHECK(check(middle, "mid_detour_a_s").ok);
    CHECK(check(middle, "mid_detour_b_s").ok);
    const MapRulesReport corner = with_choke(Vec3(1900, -900, 8));  // the Wardens' far corner
    CHECK(check(corner, "mid_detour_a_s").value > check(middle, "mid_detour_a_s").value + 1.0f);
    CHECK_FALSE(check(corner, "mid_detour_a_s").ok);
}

TEST_CASE("map rules: the playable envelope") {
    // The navmesh's walkable area: the room less the agent radius (24) on every side.
    const MapRulesReport fits = check_map(open_room(4096, 3000));
    CHECK(check(fits, "envelope_long_u").value == Approx(4096.0f - 48.0f).epsilon(0.01));
    CHECK(check(fits, "envelope_short_u").value == Approx(3000.0f - 48.0f).epsilon(0.01));
    CHECK(check(fits, "envelope_long_u").ok);
    CHECK(check(fits, "envelope_short_u").ok);
    CHECK(check(fits, "envelope_long_u").detail.view().starts_with("x "));
    const MapRulesReport big = check_map(open_room(5800, 4800));
    CHECK_FALSE(check(big, "envelope_long_u").ok);
    CHECK_FALSE(check(big, "envelope_short_u").ok);
}

TEST_CASE("map rules: long sightlines count once per lane") {
    const std::vector<u8> room = open_room(4096, 2048);  // clear lines over 2,200 u between many far-apart ends
    const MapRulesReport r = check_map(room);
    const MapRuleCheck& lanes = check(r, "long_sightline_lanes");
    CHECK(lanes.value > 2.0f);
    CHECK_FALSE(lanes.ok);
    CHECK(lanes.detail.view().find(" u") != std::string_view::npos);
    CHECK(check(r, "longest_sightline_u").value > 3000.0f);
    // Lines whose ends are both near a counted lane's are that lane: with a radius that spans the room, one lane.
    MapRuleLimits wide;
    wide.lane_radius = 1e6f;
    const MapRulesReport one = check_map(room, wide);
    CHECK(check(one, "long_sightline_lanes").value == 1.0f);
    CHECK(check(one, "long_sightline_lanes").ok);
}

TEST_CASE("map rules: the shipped maps and both test keeps pass every rule (needs the compiled maps)") {
    for (const char* name : {"ashford_keep", "mirewood_abbey", "velthar_spire", "emberforge", "frostmere_harbor",
                             "ashford_mvp", "ashford_gb"}) {
        const auto w = btest::compiled_world(name);
        if (!w) continue;
        REQUIRE(w->nav().loaded());
        const MapRulesReport r = map_rules_check(*w);
        for (const std::string& line : report_lines(r, name)) MESSAGE(line);
        for (u32 i = 0; i < r.count; ++i) {
            CHECK_MESSAGE(r.checks[i].ok, std::string(r.checks[i].key.view()) << " = " << r.checks[i].value);
        }
        CHECK(r.failures == 0);
    }
}

namespace {

// Asks a server's copy of a map, without what only a picture needs, and the whole one the same questions.
void check_same_answers(const GameWorld& server, const GameWorld& whole) {
    const grim::BspMap& a = server.bsp();
    const grim::BspMap& b = whole.bsp();
    CHECK(a.faces().empty());
    CHECK(a.vertices().empty());
    CHECK(a.lightmap_data().empty());
    CHECK(a.memory_bytes() < b.memory_bytes());
    CHECK(server.map_hash() == whole.map_hash());
    CHECK(a.entities_text() == b.entities_text());
    CHECK(server.nav().poly_count() == whole.nav().poly_count());
    CHECK(std::ranges::equal(server.brush_surfaces(), whole.brush_surfaces()));
    CHECK(std::ranges::equal(server.alpha_tested_brushes(), whole.alpha_tested_brushes()));
    REQUIRE(a.num_clusters() == b.num_clusters());
    for (i32 c = -1; c < static_cast<i32>(a.num_clusters()); ++c) {
        REQUIRE(std::memcmp(a.pvs_row(c), b.pvs_row(c), (a.num_clusters() + 7) / 8) == 0);
    }
    const MapSight server_sight(server), whole_sight(whole);
    for (i32 brush = 0; brush < static_cast<i32>(b.brushes().size()); ++brush) {
        REQUIRE(server_sight.see_through(brush) == whole_sight.see_through(brush));
    }
    grim::Rng rng(11, 24);
    const grim::Bounds room = b.world_bounds();
    const auto point = [&] {
        const f32 x = rng.range_f32(room.mins.x, room.maxs.x);
        const f32 y = rng.range_f32(room.mins.y, room.maxs.y);
        return Vec3(x, y, rng.range_f32(room.mins.z, room.maxs.z));
    };
    for (int i = 0; i < 4000; ++i) {
        const Vec3 from = point(), to = point();
        REQUIRE(a.leaf_for_point(from) == b.leaf_for_point(from));
        REQUIRE(a.cluster_for_point(from) == b.cluster_for_point(from));
        REQUIRE(a.leaf_contents_for_point(from) == b.leaf_contents_for_point(from));
        const grim::Bounds box(from - Vec3(16, 16, 36), from + Vec3(16, 16, 36));
        const i32 eye = b.cluster_for_point(to);
        REQUIRE(a.bounds_visible_from(eye, box) == b.bounds_visible_from(eye, box));
        REQUIRE(server_sight.clear(from, to) == whole_sight.clear(from, to));
        REQUIRE(server_sight.clear_of_walls(from, to) == whole_sight.clear_of_walls(from, to));
        const grim::TraceResult ta = server.collision().trace(from, to, Vec3(-16), Vec3(16), gb::kMaskPlayerSolid);
        const grim::TraceResult tb = whole.collision().trace(from, to, Vec3(-16), Vec3(16), gb::kMaskPlayerSolid);
        REQUIRE(ta.fraction == tb.fraction);
        REQUIRE(ta.brush == tb.brush);
    }
}

}  // namespace

TEST_CASE("map rules: a server's map answers like the whole one, on every map (the last ones need the compiled maps)") {
    GameWorldConfig server;
    server.keep_render_data = false;
    for (const Window window : {Window::Grating, Window::Wall, Window::FuncWall}) {
        const std::vector<u8> map = spawn_sight_map(window);
        check_same_answers(*stest::make_world(map, server), *stest::make_world(map));
    }
    for (const char* name : {"ashford_keep", "mirewood_abbey", "velthar_spire", "emberforge", "frostmere_harbor",
                             "ashford_mvp", "ashford_gb", "gb_box", "lab_movement", "spike_d"}) {
        CAPTURE(std::string(name));
        const auto whole = btest::compiled_world(name);
        if (!whole) continue;
        check_same_answers(*btest::compiled_world(name, server), *whole);
        // The map rules look at all of it: paths, sight, spawns.
        CHECK(report_lines(map_rules_check(*btest::compiled_world(name, server)), name) ==
              report_lines(map_rules_check(*whole), name));
    }
}

TEST_CASE("map rules: the shipped routes are run in laps without a skipped point (needs the compiled maps)") {
    for (const auto& [map, name] : {std::pair{"lab_movement", "bhop"},
                                    {"lab_movement", "run"},
                                    {"ashford_gb", "bhop"},
                                    {"ashford_gb", "rotate"},
                                    {"ashford_mvp", "bhop"},
                                    {"ashford_mvp", "rotate"}}) {
        CAPTURE(std::string(map));
        CAPTURE(std::string(name));
        const auto w = btest::compiled_world(map);
        if (!w) continue;
        const std::string path = std::string("content/maps/") + map + ".route.gdf";
        RouteSet routes;
        REQUIRE(routes.parse(grim_test::read_source_text(path.c_str()), path.c_str()).ok());
        const Route* route = routes.find(name);
        REQUIRE(route);
        BotBrain brain;
        REQUIRE(brain.set_route(*route));
        REQUIRE(w->add_player("runner", kTeamNone, true) == 0);
        for (u32 t = 0; t < 64 * 60; ++t) {
            w->set_player_cmd(0, brain.think(*w, 0));
            w->run_tick();
        }
        CHECK(brain.stats().laps >= 1);
        CHECK(brain.stats().skipped_waypoints == 0);
    }
}
