// SPELLSTRIKE's map rules (game/server/map_rules.h, docs/design/map-rules.md):
// the limit sets, the report lines, route timing with a timed portcullis, each
// rule on small baked maps (spawn sight and what counts as see-through, the mid
// lead when both sides bunny-hop, first contact and engagement areas, the
// envelope, long lanes), and the MVP map with the MVP limits and the shipped
// maps with the pre-alpha limits when their compiled .gbsp are available.
//
// The MVP-map case reads <base>/maps/<kMvpMap>.gbsp from
// $GRIM_MAP_RULES_BASE (dev.py validate and the CI content job set it), else
// from build/<preset>/base of the usual presets; without one it is skipped
// with a message, unless $GRIM_MAP_RULES_REQUIRED is set (CI): then it fails.
#include <doctest.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "bot_test_util.h"
#include "game/server/map_rules.h"

using namespace game;

namespace {

// The MVP layout (PREALPHA_PLAN 4.3), kept as a test map since the rebuilt ashford_keep took its name.
constexpr const char* kMvpMap = "ashford_mvp";
// The shipped maps (content/defs/maps.gdf): each passes the pre-alpha rule set.
constexpr const char* kShippedMaps[] = {"ashford_keep", "mirewood_abbey", "velthar_spire", "emberforge",
                                        "frostmere_harbor"};

using btest::gated_map;
using btest::kGateDelay;
using btest::kGateSpeed;
namespace gb = grim::gbsp;

std::vector<std::string> report_lines(const MapRulesReport& r, const char* set, const char* map = "test") {
    std::vector<std::string> lines;
    map_rules_write(
        r, map, set,
        [](const char* line, void* user) { static_cast<std::vector<std::string>*>(user)->emplace_back(line); }, &lines);
    return lines;
}

void print_report(const char* map, const MapRulesReport& r, const char* set) {
    for (const std::string& line : report_lines(r, set, map)) MESSAGE(std::string(map) << ": " << line);
}

const MapRuleCheck& check(const MapRulesReport& r, const char* key) {
    const MapRuleCheck* c = r.find(key);
    REQUIRE_MESSAGE(c, key);
    return *c;
}

// ---- The spawn-sight map --------------------------------------------------------------------
//
//   x -1400                 -400        400                   1400
//   +--------------------------+  door  +----------------------+
//   | Covenant  zone |x<-900   |   (N)  |           Wardens    |
//   |  spawns x -1200          W        E          spawns 1200 |
//   |                       [window]    |                      |
//   +--------------------------+--------+ door (S) ------------+
//
// Wall W (x -400) has a door at its north end, wall E (x 400) at its south end: no straight
// line joins the buy zones. The window y -400..-100 of wall W (sill 40 u) holds `window`; through it a
// Covenant spawn point sees the middle the Wardens reach through door E within 7 s.
enum class Window { Wall, FuncWall, NamedDoor, TouchDoor, Portcullis, Grating, Open };

constexpr f32 kRoomX = 1400.0f;
constexpr f32 kRoomY = 1024.0f;
constexpr f32 kWallX = 400.0f;
constexpr f32 kDoorFrom = 768.0f;  // |y| beyond this is a door
constexpr f32 kWindowLo = -400.0f;
constexpr f32 kWindowHi = -100.0f;
constexpr f32 kHeight = 384.0f;
constexpr f32 kSill = 40.0f;
constexpr f32 kLintel = 200.0f;

void add_spawn_sight_entities(stest::MapBuilder& b) {
    const auto kv = stest::MapBuilder::kv;
    const auto zone = [&](f32 x0, f32 x1, const char* team) {
        const u32 m = b.model_box(Vec3(x0, -kRoomY, 0), Vec3(x1, kRoomY, 128), gb::kContentsBuyZone);
        b.entity(kv("classname", "func_buyzone") + kv("model", "*" + std::to_string(m)) + kv("team", team));
    };
    zone(-kRoomX, -900.0f, "1");
    zone(900.0f, kRoomX, "2");
    const auto nexus = [&](Vec3 c, const char* site) {
        const u32 m = b.model_box(c - Vec3(128, 128, 0), c + Vec3(128, 128, 128), gb::kContentsNexus);
        b.entity(kv("classname", "func_nexus") + kv("model", "*" + std::to_string(m)) + kv("site", site));
    };
    nexus(Vec3(0, 400, 0), "A");
    nexus(Vec3(0, -400, 0), "B");
    for (int i = 0; i < 5; ++i) {
        const f32 y = -400.0f + 200.0f * static_cast<f32>(i);
        b.entity(kv("classname", "info_player_covenant") + kv("origin", stest::MapBuilder::vec(Vec3(-1200, y, 40))));
        b.entity(kv("classname", "info_player_warden") + kv("origin", stest::MapBuilder::vec(Vec3(1200, y, 40))));
    }
}

// The map's bytes with one alpha-tested face ('{' texture) on the west side of the box mins..maxs.
std::vector<u8> build_with_grating_face(stest::MapBuilder& b, Vec3 mins, Vec3 maxs) {
    std::vector<gb::Plane> planes = b.col.planes();
    gb::Plane west{};
    west.normal[0] = -1.0f;
    west.dist = -mins.x;
    west.type = 3;
    planes.push_back(west);
    gb::Material mat{};
    std::snprintf(mat.name, sizeof(mat.name), "{grate1");
    mat.width = 64;
    mat.height = 64;
    mat.flags = gb::kMatAlphaTest;
    gb::Face face{};
    face.plane = static_cast<u32>(planes.size() - 1);
    face.flags = gb::kFaceAlphaTest | gb::kFaceNoLight;
    face.lm_page = -1;
    for (u8& s : face.styles) s = gb::kStyleUnused;
    const f32 fmin[3] = {mins.x, mins.y, mins.z};
    const f32 fmax[3] = {mins.x, maxs.y, maxs.z};
    for (int i = 0; i < 3; ++i) {
        face.mins[i] = fmin[i];
        face.maxs[i] = fmax[i];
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
    stest::MapBuilder b;
    b.room(Vec3(-kRoomX, -kRoomY, 0), Vec3(kRoomX, kRoomY, kHeight));
    if (walls) {
        // Wall W: solid from the south wall to the window, from the window to the north door.
        b.world_box(Vec3(-kWallX - 16, -kRoomY, 0), Vec3(-kWallX + 16, kWindowLo, kHeight));
        b.world_box(Vec3(-kWallX - 16, kWindowHi, 0), Vec3(-kWallX + 16, kDoorFrom, kHeight));
        // Wall E: solid from the south door to the north wall.
        b.world_box(Vec3(kWallX - 16, -kDoorFrom, 0), Vec3(kWallX + 16, kRoomY, kHeight));
    }
    add_spawn_sight_entities(b);
    // The window: a sill too high to step over, a lintel above; eyes (64 u) look through it.
    const Vec3 lo(-kWallX - 16, kWindowLo, kSill);
    const Vec3 hi(-kWallX + 16, kWindowHi, kLintel);
    b.world_box(Vec3(lo.x, lo.y, 0), Vec3(hi.x, hi.y, kSill));
    b.world_box(Vec3(lo.x, lo.y, kLintel), Vec3(hi.x, hi.y, kHeight));
    const auto kv = stest::MapBuilder::kv;
    const auto model = [&](const std::string& keys) {
        const u32 m = b.model_box(lo, hi);
        b.entity(keys + kv("model", "*" + std::to_string(m)));
    };
    switch (window) {
        case Window::Wall: b.world_box(lo, hi); break;
        case Window::FuncWall: model(kv("classname", "func_wall")); break;
        case Window::NamedDoor:
            model(kv("classname", "func_door") + kv("targetname", "vault") + kv("angle", "-1"));
            break;
        case Window::TouchDoor: model(kv("classname", "func_door") + kv("angle", "-1")); break;
        case Window::Portcullis: model(kv("classname", "func_portcullis") + kv("open_delay", "20")); break;
        case Window::Grating: b.world_box(lo, hi); return btest::with_navmesh(build_with_grating_face(b, lo, hi));
        case Window::Open: break;
    }
    return btest::with_navmesh(b.build("spawn_sight_test", 0x5157));
}

MapRulesReport check_map(const std::vector<u8>& bytes, const MapRuleLimits& lim = MapRuleLimits{}) {
    const std::unique_ptr<GameWorld> w = stest::make_world(bytes, GameWorldConfig(), "map_rules_test");
    REQUIRE(w->nav().loaded());
    return map_rules_check(*w, lim);
}

// A room `sx` x `sy` (centred) with the bots' Sunder entities (spawns at x +-1800).
std::vector<u8> open_room(f32 sx, f32 sy) {
    stest::MapBuilder b;
    b.room(Vec3(-sx * 0.5f, -sy * 0.5f, 0), Vec3(sx * 0.5f, sy * 0.5f, kHeight));
    btest::add_sunder_entities(b);
    return btest::with_navmesh(b.build("map_rules_room", 0x0E9));
}

// The bots' room cut in two halves by a wall along x = 0 with a 160-unit door at each y of `doors`.
// With `screens`, a wall 300 u in front of each door on both sides hides the door from the far
// approaches, so two rushing teams see each other only close to it.
std::vector<u8> halves_map(std::initializer_list<f32> doors, bool screens) {
    constexpr f32 kDoor = 80.0f;      // half the door's width
    constexpr f32 kScreen = 220.0f;   // half the screen's
    constexpr f32 kScreenX = 300.0f;  // from the door
    stest::MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, kHeight));
    f32 from = -1024.0f;
    for (const f32 y : doors) {
        b.world_box(Vec3(-16, from, 0), Vec3(16, y - kDoor, kHeight));
        from = y + kDoor;
        if (!screens) continue;
        for (const f32 x : {-kScreenX, kScreenX}) {
            b.world_box(Vec3(x - 8, y - kScreen, 0), Vec3(x + 8, y + kScreen, kHeight));
        }
    }
    b.world_box(Vec3(-16, from, 0), Vec3(16, 1024, kHeight));
    btest::add_sunder_entities(b);
    return btest::with_navmesh(b.build("halves_test", 0x4A1F));
}

}  // namespace

TEST_CASE("map rules: the limit sets") {
    const MapRuleLimits pre = map_rule_limits(MapRuleSet::Prealpha);
    const MapRuleLimits mvp = map_rule_limits(MapRuleSet::Mvp);
    // PREALPHA_PLAN 4.2.
    CHECK(pre.covenant.lo == 12.0f);
    CHECK(pre.covenant.hi == 18.0f);
    CHECK(pre.warden.lo == 5.0f);
    CHECK(pre.rotation.hi == 14.0f);
    CHECK(pre.mid_lead.lo == 0.0f);
    CHECK(pre.contact.lo == 7.0f);
    CHECK(pre.contact.hi == 10.0f);
    CHECK(pre.min_early_areas == 2);
    CHECK(pre.contact_window_seconds == 15.0f);
    CHECK(pre.engagement_areas.lo == 3.0f);
    CHECK(pre.engagement_areas.hi == 5.0f);
    CHECK(pre.max_sightline == 2800.0f);
    CHECK(pre.run_speed * pre.bhop_cap == doctest::Approx(288.0f));
    CHECK(pre.envelope_long.lo == 2800.0f);
    CHECK(pre.envelope_short.hi == 3500.0f);
    CHECK((pre.contact_rule && pre.spawn_sight_rule && pre.envelope_rule && pre.bhop_rule && pre.lanes_rule));
    // The MVP's bands, without the pre-alpha's rules; the measurement is the same.
    CHECK(mvp.covenant.lo == 18.0f);
    CHECK(mvp.warden.hi == 12.0f);
    CHECK(mvp.mid_lead.hi == 4.0f);
    CHECK_FALSE((mvp.contact_rule || mvp.spawn_sight_rule || mvp.envelope_rule || mvp.bhop_rule || mvp.lanes_rule));
    CHECK(mvp.max_sightline == 4000.0f);
    CHECK(mvp.run_speed == pre.run_speed);
    MapRuleSet s = MapRuleSet::Mvp;
    CHECK(map_rule_set_parse("", &s));
    CHECK(s == MapRuleSet::Prealpha);
    CHECK(map_rule_set_parse("mvp", &s));
    CHECK(s == MapRuleSet::Mvp);
    CHECK_FALSE(map_rule_set_parse("bogus", &s));
    CHECK(std::string(map_rule_set_name(MapRuleSet::Prealpha)) == "prealpha");
}

TEST_CASE("map rules: the report lines") {
    MapRulesReport r;
    r.add("navmesh", 1.0f, 1.0f, 1.0f);
    MapRuleCheck* bhop = r.add("mid_lead_bhop_s", 1.25f, 1.5f, kMapRuleNoLimit);
    REQUIRE(bhop);
    bhop->detail.assign("from (1 2 3) to (4 5 6)");
    r.add("covenant_to_a_s", 14.5f, MapRuleBand{12.0f, 18.0f});
    const std::vector<std::string> lines = report_lines(r, "prealpha");
    const std::vector<std::string> expected = {
        "map_rules: map test limits prealpha",
        "map_rules: navmesh = 1 [1..1] PASS",
        "map_rules: mid_lead_bhop_s = 1.25 [1.5..inf] FAIL",
        "map_rules: mid_lead_bhop_s detail: from (1 2 3) to (4 5 6)",
        "map_rules: covenant_to_a_s = 14.5 [12..18] PASS",
        "map_rules: FAIL (1 rule(s))",
    };
    CHECK(lines == expected);
    MapRulesReport ok;
    ok.add("navmesh", 1.0f, 1.0f, 1.0f);
    CHECK(report_lines(ok, "mvp").back() == "map_rules: PASS");
    CHECK(report_lines(ok, "mvp", "gb_box").front() == "map_rules: map gb_box limits mvp");
}

TEST_CASE("map rules: a route waits at a timed gate until it lets a standing player through") {
    MapGate gate;
    gate.box = grim::Bounds(Vec3(-16, -100, 0), Vec3(16, 100, 200));
    gate.open_seconds = 5.0f;
    const Vec3 line[] = {Vec3(-480, 0, 0), Vec3(480, 0, 0)};
    // 464 units to the gate (1.93 s at 240), wait until 5 s, then 496 units (2.07 s).
    CHECK(map_route_seconds(line, 2, &gate, 1, 240.0f) == doctest::Approx(5.0f + 496.0f / 240.0f));
    // No gate, or a gate already open on arrival: just the walk.
    CHECK(map_route_seconds(line, 2, nullptr, 0, 240.0f) == doctest::Approx(4.0f));
    gate.open_seconds = 1.0f;
    CHECK(map_route_seconds(line, 2, &gate, 1, 240.0f) == doctest::Approx(4.0f));
    // A route that passes beside the gate does not wait.
    gate.open_seconds = 5.0f;
    const Vec3 beside[] = {Vec3(-480, 300, 0), Vec3(480, 300, 0)};
    CHECK(map_route_seconds(beside, 2, &gate, 1, 240.0f) == doctest::Approx(4.0f));
}

TEST_CASE("map rules: the checks of a small map, with the portcullis in the spawn door") {
    const std::unique_ptr<GameWorld> w = stest::make_world(gated_map(), GameWorldConfig(), "map_rules_test");
    REQUIRE(w->nav().loaded());
    const MapRuleLimits lim = map_rule_limits(MapRuleSet::Mvp);
    MapGate gates[kMaxMapGates];
    REQUIRE(map_rule_gates(*w, lim, gates, kMaxMapGates) == 1);
    CHECK(gates[0].open_seconds == doctest::Approx(kGateDelay + lim.pass_height / kGateSpeed));
    const MapRulesReport r = map_rules_check(*w, lim);
    print_report("map_rules_test", r, "mvp");
    // A small map: the structure checks pass, the timings are the map's own.
    for (const char* key :
         {"navmesh", "sites_on_navmesh", "spawns_connected", "spawns_outside_buy_zone", "a_plant_spot_hints",
          "b_plant_spot_hints", "a_plant_spots_outside_nexus", "a_warden_hold_hints", "b_covenant_post_plant_hints",
          "choke_hints", "sniper_spot_hints", "hints_off_navmesh", "hints_unreachable"}) {
        CHECK_MESSAGE(check(r, key).ok, key << " = " << check(r, key).value);
    }
    // The MVP set has none of the pre-alpha's rules.
    for (const char* key : {"mid_lead_bhop_s", "first_contact_s", "engagement_areas", "long_sightline_lanes",
                            "envelope_long_u", "spawn_sight_buy_zones", "spawn_sight_early_reach"}) {
        CHECK_MESSAGE(r.find(key) == nullptr, key);
    }
    // Every Covenant route goes through the gate: it arrives after the gate opens.
    const MapRuleCheck& to_a = check(r, "covenant_to_a_s");
    const f32 walk = w->nav().path_length(Vec3(-1800, 0, 0), btest::kNexusA) / lim.run_speed;
    CHECK(to_a.value > gates[0].open_seconds);
    CHECK(to_a.value > walk);
    // The Wardens' side has no gate.
    CHECK(check(r, "wardens_to_a_s").value < to_a.value);
    // A 4096-unit room has sight lines past 2,400 units; the detail names their ends.
    const MapRuleCheck& sight = check(r, "longest_sightline_u");
    CHECK(sight.value > 2400.0f);
    CHECK(sight.detail.view().substr(0, 6) == "from (");
}

TEST_CASE("map rules: spawn sight between the buy zones") {
    // The dog-leg walls hide the zones from each other.
    const MapRulesReport hidden = check_map(spawn_sight_map(Window::Wall));
    print_report("spawn_sight", hidden, "prealpha");
    CHECK(check(hidden, "spawn_sight_buy_zones").ok);
    CHECK(check(hidden, "spawn_sight_buy_zones").value == 0.0f);
    // Without them every pair of zone samples is in sight: the rule fails and names a pair.
    const MapRulesReport open = check_map(spawn_sight_map(Window::Open, false));
    const MapRuleCheck& c = check(open, "spawn_sight_buy_zones");
    CHECK_FALSE(c.ok);
    CHECK(c.value > 100.0f);
    CHECK(c.detail.view().substr(0, 10) == "covenant (");
    CHECK(c.detail.view().find("sees wardens (") != std::string_view::npos);
}

TEST_CASE("map rules: spawn sight to where the enemy is in the first 7 s, through what a player sees through") {
    // A solid wall in the gap: nothing the Wardens reach early is in sight of a Covenant spawn.
    const MapRulesReport wall = check_map(spawn_sight_map(Window::Wall));
    CHECK(check(wall, "spawn_sight_early_reach").ok);
    // Through the gap, a Covenant spawn point sees the middle the Wardens reach through door E,
    // while the buy zones still cannot see each other.
    const MapRulesReport open = check_map(spawn_sight_map(Window::Open));
    print_report("spawn_sight_open", open, "prealpha");
    const MapRuleCheck& c = check(open, "spawn_sight_early_reach");
    CHECK_FALSE(c.ok);
    CHECK(check(open, "spawn_sight_buy_zones").ok);
    CHECK(c.detail.view().substr(0, 16) == "covenant spawn (");
    CHECK(c.detail.view().find("wardens reach it in") != std::string_view::npos);
    // See-through fillers count as open; a door only the map can open counts as closed.
    struct Case {
        Window window;
        bool sees;
        const char* name;
    };
    for (const Case k :
         {Case{Window::FuncWall, true, "func_wall window"}, Case{Window::Portcullis, true, "portcullis bars"},
          Case{Window::TouchDoor, true, "door a player opens"}, Case{Window::Grating, true, "alpha-tested grating"},
          Case{Window::NamedDoor, false, "door with a targetname"}}) {
        const MapRulesReport r = check_map(spawn_sight_map(k.window));
        CHECK_MESSAGE(check(r, "spawn_sight_early_reach").ok == !k.sees, std::string(k.name));
    }
}

TEST_CASE("map rules: MapSight sees through the alpha-tested brush and not through the wall") {
    for (const Window win : {Window::Grating, Window::Wall}) {
        const std::unique_ptr<GameWorld> w =
            stest::make_world(spawn_sight_map(win), GameWorldConfig(), "map_rules_test");
        const MapSight sight(*w);
        const Vec3 a(-1000, -250, 64);
        const Vec3 b(0, -250, 64);
        CHECK(w->collision().trace(a, b, Vec3(), Vec3(), gb::kMaskShot).hit());  // both stop a spell
        CHECK(sight.clear(a, b) == (win == Window::Grating));
    }
}

TEST_CASE("map rules: the Wardens' mid lead when both sides bunny-hop") {
    // The Wardens' way to the choke (x 1100) crosses a portcullis at x 1200 that opens 10 s after
    // the freeze: they wait at it at either speed, while the Covenant's 2,900 units shrink with
    // speed. 240 u/s: a lead of about 1.0 s (in 0..2.5); 288 u/s: the Covenant is there first.
    stest::MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, kHeight));
    b.world_box(Vec3(1192, -1024, 0), Vec3(1208, -64, kHeight));
    b.world_box(Vec3(1192, 64, 0), Vec3(1208, 1024, kHeight));
    const auto kv = stest::MapBuilder::kv;
    const u32 gate = b.model_box(Vec3(1192, -64, 0), Vec3(1208, 64, 160));
    b.entity(kv("classname", "func_portcullis") + kv("model", "*" + std::to_string(gate)) + kv("open_delay", "10") +
             kv("speed", "144"));
    b.entity(kv("classname", "info_nav_hint") + kv("origin", "1100 0 8") + kv("hint", "2") + kv("team", "0"));
    btest::add_sunder_entities(b);
    const MapRulesReport r = check_map(btest::with_navmesh(b.build("bhop_lead_test", 0xB409)));
    print_report("bhop_lead", r, "prealpha");
    const MapRuleCheck& run = check(r, "mid_lead_s");
    const MapRuleCheck& hop = check(r, "mid_lead_bhop_s");
    CHECK(run.ok);
    CHECK(run.value == doctest::Approx(1.0f).epsilon(0.25));
    CHECK_FALSE(hop.ok);
    CHECK(hop.value == doctest::Approx(-0.9f).epsilon(0.25));
    CHECK(hop.hi >= kMapRuleNoLimit);
}

TEST_CASE("map rules: first contact and the engagement areas of two rushes") {
    // An open room: the teams see each other from their spawns, and there is one front.
    const MapRulesReport open = check_map(open_room(4096.0f, 2048.0f));
    print_report("contact_open", open, "prealpha");
    CHECK(check(open, "first_contact_s").value < 1.0f);
    CHECK_FALSE(check(open, "first_contact_s").ok);
    CHECK(check(open, "early_engagement_areas").value == 0.0f);
    CHECK(check(open, "engagement_areas").value == 1.0f);
    // Two doors near the side walls, each behind screens: two fights, none before the teams are near a door.
    const MapRulesReport two = check_map(halves_map({-720.0f, 720.0f}, true));
    print_report("contact_two", two, "prealpha");
    const MapRuleCheck& contact = check(two, "first_contact_s");
    CHECK(contact.ok);
    CHECK(contact.detail.view().substr(0, 10) == "covenant (");
    CHECK(check(two, "early_engagement_areas").value == 2.0f);
    CHECK(check(two, "early_engagement_areas").ok);
    CHECK(check(two, "engagement_areas").value == 2.0f);
    CHECK_FALSE(check(two, "engagement_areas").ok);
    // A third door on the straight way adds an area, whose contact is earlier than the band.
    const MapRulesReport three = check_map(halves_map({-720.0f, 0.0f, 720.0f}, true));
    const MapRuleCheck& areas = check(three, "engagement_areas");
    CHECK(areas.value == 3.0f);
    CHECK(areas.ok);
    CHECK(areas.detail.view().find("; (") != std::string_view::npos);  // one place per area
    CHECK(check(three, "early_engagement_areas").value == 2.0f);
    CHECK_FALSE(check(three, "first_contact_s").ok);
    // One door: both teams have to meet there.
    const MapRulesReport one = check_map(halves_map({0.0f}, true));
    CHECK(check(one, "engagement_areas").value == 1.0f);
    CHECK_FALSE(check(one, "engagement_areas").ok);
    CHECK_FALSE(check(one, "early_engagement_areas").ok);
    // Without the screens the same doors are seen through from afar.
    const MapRulesReport seen = check_map(halves_map({-720.0f, 720.0f}, false));
    CHECK(check(seen, "first_contact_s").value < contact.value);
    CHECK_FALSE(check(seen, "first_contact_s").ok);
}

TEST_CASE("map rules: map_pace_write prints the places and the areas for the picture") {
    const std::vector<u8> map = halves_map({-720.0f, 720.0f}, true);
    const std::unique_ptr<GameWorld> w = stest::make_world(map, GameWorldConfig(), "map_pace_test");
    REQUIRE(w->nav().loaded());
    struct Lines {
        u32 places = 0;
        u32 areas = 0;
        u32 covenant_first = 0;
    } lines;
    map_pace_write(
        *w, MapRuleLimits{},
        [](const char* line, void* user) {
            Lines& out = *static_cast<Lines*>(user);
            f32 x = 0, y = 0, z = 0, covenant = 0, wardens = 0;
            if (std::sscanf(line, "map_pace: place %f %f %f covenant %f wardens %f", &x, &y, &z, &covenant, &wardens) ==
                5) {
                ++out.places;
                if (covenant < wardens) ++out.covenant_first;
            }
            f32 a[9] = {}, contact = 0;
            if (std::sscanf(line, "map_pace: area %f %f %f contact %f from %f %f %f to %f %f %f", &a[0], &a[1], &a[2],
                            &contact, &a[3], &a[4], &a[5], &a[6], &a[7], &a[8]) == 10) {
                ++out.areas;
                CHECK(std::fabs(std::fabs(a[1]) - 720.0f) < 200.0f);  // at a door
                CHECK(contact >= 7.0f);
            }
        },
        &lines);
    CHECK(lines.places > 100);
    CHECK(lines.areas == 2);
    CHECK(lines.covenant_first > lines.places / 3);
    CHECK(lines.covenant_first < lines.places * 2 / 3);
}

TEST_CASE("map rules: the way to a site through mid costs little") {
    const auto with_choke = [](Vec3 at) {
        stest::MapBuilder b;
        b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, kHeight));
        btest::add_sunder_entities(b);
        const auto kv = stest::MapBuilder::kv;
        b.entity(kv("classname", "info_nav_hint") + kv("origin", stest::MapBuilder::vec(at)) + kv("hint", "2") +
                 kv("team", "0"));
        return check_map(btest::with_navmesh(b.build("mid_detour_test", 0x3D70)));
    };
    // The choke in the middle of an open room is nearly on the way to both sites.
    const MapRulesReport near_mid = with_choke(Vec3(0, 0, 8));
    CHECK(check(near_mid, "mid_detour_a_s").ok);
    CHECK(check(near_mid, "mid_detour_b_s").ok);
    // A choke in the Wardens' far corner: from there back to site A is a detour.
    const MapRulesReport corner = with_choke(Vec3(1900, -900, 8));
    CHECK(check(corner, "mid_detour_a_s").value > check(near_mid, "mid_detour_a_s").value + 1.0f);
    CHECK_FALSE(check(corner, "mid_detour_a_s").ok);
}

TEST_CASE("map rules: the playable envelope") {
    // The navmesh's walkable area: the room less the agent radius (24) on every side.
    const MapRulesReport fits = check_map(open_room(4096.0f, 3000.0f));
    CHECK(check(fits, "envelope_long_u").value == doctest::Approx(4096.0f - 48.0f).epsilon(0.01));
    CHECK(check(fits, "envelope_short_u").value == doctest::Approx(3000.0f - 48.0f).epsilon(0.01));
    CHECK(check(fits, "envelope_long_u").ok);
    CHECK(check(fits, "envelope_short_u").ok);
    CHECK(check(fits, "envelope_long_u").detail.view().substr(0, 2) == "x ");
    // The size of the first pre-alpha maps (until 2026-12-22) is too big on both sides.
    const MapRulesReport big = check_map(open_room(5800.0f, 4800.0f));
    CHECK_FALSE(check(big, "envelope_long_u").ok);
    CHECK_FALSE(check(big, "envelope_short_u").ok);
}

TEST_CASE("map rules: long sightlines count once per lane") {
    // An open 4096-unit room: clear lines over 2,200 u between many far-apart ends.
    const std::vector<u8> room = open_room(4096.0f, 2048.0f);
    const MapRulesReport r = check_map(room);
    const MapRuleCheck& lanes = check(r, "long_sightline_lanes");
    CHECK(lanes.value > 2.0f);
    CHECK_FALSE(lanes.ok);
    CHECK(lanes.detail.view().find(" u") != std::string_view::npos);
    // Lines whose ends are both near a counted lane's are that lane: with a radius that spans the
    // room, all of them are one lane.
    MapRuleLimits wide;
    wide.lane_radius = 1e6f;
    const MapRulesReport one = check_map(room, wide);
    CHECK(check(one, "long_sightline_lanes").value == 1.0f);
    CHECK(check(one, "long_sightline_lanes").ok);
    // The longest-sightline rule is unchanged by the lanes.
    CHECK(check(r, "longest_sightline_u").value > 3000.0f);
}

TEST_CASE("map rules: the MVP map passes every MVP rule (needs the compiled map)") {
    const std::string path = btest::find_compiled_map(kMvpMap);
    if (path.empty()) {
        if (std::getenv("GRIM_MAP_RULES_REQUIRED"))
            FAIL("no compiled " << kMvpMap << ".gbsp (set GRIM_MAP_RULES_BASE)");
        MESSAGE("skipping: no compiled " << kMvpMap << ".gbsp (tools/build_content.py, or set GRIM_MAP_RULES_BASE)");
        return;
    }
    std::vector<u8> bytes;
    REQUIRE(btest::read_bytes(path, &bytes));
    const std::unique_ptr<GameWorld> w = stest::make_world(bytes, GameWorldConfig(), kMvpMap);
    REQUIRE(w->nav().loaded());
    const MapRulesReport r = map_rules_check(*w, map_rule_limits(MapRuleSet::Mvp));
    print_report(kMvpMap, r, "mvp");
    for (u32 i = 0; i < r.count; ++i) {
        CHECK_MESSAGE(r.checks[i].ok, std::string(r.checks[i].key.view()) << " = " << r.checks[i].value);
    }
    CHECK(r.failures == 0);
}

TEST_CASE("map rules: every shipped map passes every pre-alpha rule (needs the compiled maps)") {
    for (const char* name : kShippedMaps) {
        CAPTURE(name);
        const std::string path = btest::find_compiled_map(name);
        if (path.empty()) {
            if (std::getenv("GRIM_MAP_RULES_REQUIRED"))
                FAIL("no compiled " << name << ".gbsp (set GRIM_MAP_RULES_BASE)");
            MESSAGE("skipping: no compiled " << name << ".gbsp (tools/build_content.py, or set GRIM_MAP_RULES_BASE)");
            continue;
        }
        std::vector<u8> bytes;
        REQUIRE(btest::read_bytes(path, &bytes));
        const std::unique_ptr<GameWorld> w = stest::make_world(bytes, GameWorldConfig(), name);
        REQUIRE(w->nav().loaded());
        const MapRulesReport r = map_rules_check(*w, map_rule_limits(MapRuleSet::Prealpha));
        print_report(name, r, "prealpha");
        for (u32 i = 0; i < r.count; ++i) {
            CHECK_MESSAGE(r.checks[i].ok, std::string(r.checks[i].key.view()) << " = " << r.checks[i].value);
        }
        CHECK(r.failures == 0);
    }
}
