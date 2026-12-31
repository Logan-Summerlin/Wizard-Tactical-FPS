// What a round trip of up to 200 ms does to a fight: does aiming at the screen hit, how long are players still hit who
// reached cover, whom does a peek favour, and do the player's own casts and projectiles show when they are made. The
// server, the clients and the network are real, the players' aim is perfect: what is left is the netcode.
#include <doctest.h>

#include <cmath>
#include <string>
#include <vector>

#include "latency_test_util.h"

using namespace game;
using namespace netsim_test;

namespace {

constexpr f64 kTickMs = 1000.0 / 64.0;

// A flat yard with one wall from (300, 0) to (332, 600).
std::vector<u8> build_corner_map() {
    grim::CollisionBuilder col;
    constexpr f32 kHeight = 256.0f;
    col.add_box(Vec3(-1056, -1056, -32), Vec3(1056, 1056, 0));
    col.add_box(Vec3(-1056, -1056, kHeight), Vec3(1056, 1056, kHeight + 32));
    col.add_box(Vec3(-1056, -1056, 0), Vec3(-1024, 1056, kHeight));
    col.add_box(Vec3(1024, -1056, 0), Vec3(1056, 1056, kHeight));
    col.add_box(Vec3(-1024, -1056, 0), Vec3(1024, -1024, kHeight));
    col.add_box(Vec3(-1024, 1024, 0), Vec3(1024, 1056, kHeight));
    col.add_box(Vec3(300, 0, 0), Vec3(332, 600, kHeight));
    std::string ents = "{\n\"classname\" \"worldspawn\"\n}\n";
    for (const char* origin : {"-900 0 40", "900 0 40", "-900 200 40", "900 200 40"}) {
        ents += std::string("{\n\"classname\" \"info_player_start\"\n\"origin\" \"") + origin + "\"\n}\n";
    }
    grim::GbspWriter w;
    w.set_source("netsim_room", 0x5EEDC0DE);
    w.set_entities(ents);
    w.set_planes(col.planes());
    w.set_brushes(col.brushes());
    w.set_brush_sides(col.sides());
    w.set_models(col.models());
    return write_map(w);
}

bool clear_way(const grim::CollisionWorld& world, Vec3 from, Vec3 to) {
    return !world.trace(from, to, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit();
}

bool any_box_in_view(const grim::CollisionWorld& world, Vec3 eye, const CharacterHitboxSet& set) {
    for (u32 i = 0; i < set.count; ++i) {
        if (clear_way(world, eye, set.boxes[i].center)) return true;
    }
    return false;
}

// Whether player `to` stands in view of player `from`, on the server and now.
bool exposed(LatencyLab& lab, u32 from, u32 to) {
    CharacterHitboxSet set;
    const u32 entity = GameWorld::player_entity_index(lab.seat(to).slot);
    if (!ServerSpellTraceWorld::live_boxes(lab.world(), *lab.spells().hitboxes, entity, set)) return false;
    return any_box_in_view(lab.world().collision(), spell_eye(lab.player(from).pm), set);
}

Vec3 client_eye(const NetClient& c) {
    const PmoveState& pm = c.local_view().state.pm;
    return pm.origin + Vec3(0.0f, 0.0f, pm.view_offset);
}

// Seat `i` cannot die and has always something to cast.
void refresh(LatencyLab& lab, u32 i) {
    PlayerComponent& p = lab.player(i);
    p.health = 100.0f;
    if (p.held_index < kMaxInventory) p.spell.charges[p.held_index] = 10;
}

// Calls `hit` for each damage that seat 0 did in the last tick.
template <typename Fn>
void each_hit_of_first(LatencyLab& lab, const Fn& hit) {
    const EntityHandle shooter = lab.world().player_handle(lab.seat(0).slot);
    for (const GameEvent& e : lab.world().events()) {
        if (e.type == GameEventType::DamageTaken && e.other == shooter) hit(e);
    }
}

struct Aim {
    u32 shots = 0;
    u32 hits = 0;  // on the head when that was the aim, else anywhere
};

// Shots at the head or chest (`group`) of a player who strafes 500 units away, each aimed exactly at what the shooter's
// screen shows.
Aim shoot_strafing_player(const Link& shooter, u8 group) {
    LatencyLab lab({shooter, Link{20.0f}}, build_corner_map);
    lab.place(0, Vec3(-300, -500, 40));
    lab.place(1, Vec3(200, -500, 40));
    lab.give(0, "stormcaller_staff");
    const u32 target = lab.seat(1).slot;
    u32 strafe = 0;
    lab.seat(1).drive = [&](const NetClient&, UserCmd& cmd) {
        usercmd_set_angles(cmd, grim::Angles(0, 180, 0));
        cmd.side = (strafe++ / 50) % 2 ? 127 : -127;
    };
    Aim r;
    u32 n = 0;
    lab.seat(0).drive = [&](const NetClient& c, UserCmd& cmd) {
        const EntityState* es = shown_entity(c, target);
        if (!es) return;
        look_at(c, box_center(shown_boxes(*es), group), cmd);
        // The drift of a shot is over by the next one; the odd number meets every phase of the strafing.
        ++n;
        if (n > 64 && n % 117 == 0) {
            cmd.buttons = kButtonCast;
            ++r.shots;
        }
    };
    lab.run(40.0, [&] {
        refresh(lab, 0);
        refresh(lab, 1);
        each_hit_of_first(
            lab, [&](const GameEvent& e) { r.hits += group != kHitHead || (e.iparam & 0xFF) == kHitHead ? 1u : 0u; });
    });
    return r;
}

struct Retreat {
    u32 shots = 0;
    u32 hits = 0;
    f64 worst_ms = 0.0;  // from the last moment the target was in view to a hit
};

// A player walks behind the wall again and again; the shooter casts at the last moment they see them.
Retreat shoot_into_cover(const Link& shooter) {
    LatencyLab lab({shooter, Link{20.0f}}, build_corner_map);
    lab.place(0, Vec3(-300, -100, 40));
    lab.place(1, Vec3(500, -150, 40));
    lab.give(0, "stormcaller_staff");
    const u32 target = lab.seat(1).slot;
    bool going_in = true;
    lab.seat(1).drive = [&](const NetClient& c, UserCmd& cmd) {
        usercmd_set_angles(cmd, grim::Angles(0, 180, 0));
        const f32 y = c.local_view().state.pm.origin.y;
        if (y > 120.0f) going_in = false;
        if (y < -200.0f) going_in = true;
        cmd.side = going_in ? 127 : -127;
    };
    Retreat r;
    f32 last_y = 0.0f;
    bool ready = true;
    lab.seat(0).drive = [&](const NetClient& c, UserCmd& cmd) {
        const EntityState* es = shown_entity(c, target);
        if (!es) return;
        const Vec3 chest = box_center(shown_boxes(*es), kHitChest);
        look_at(c, chest, cmd);
        const Vec3 eye = client_eye(c);
        const bool last_moment =
            clear_way(c.collision(), eye, chest) && !clear_way(c.collision(), eye, chest + Vec3(0.0f, 8.0f, 0.0f));
        if (chest.y < -100.0f) ready = true;
        if (ready && chest.y > last_y && last_moment) {
            cmd.buttons = kButtonCast;
            ++r.shots;
            ready = false;
        }
        last_y = chest.y;
    };
    u32 last_in_view = 0;
    lab.run(40.0, [&] {
        refresh(lab, 0);
        refresh(lab, 1);
        if (exposed(lab, 0, 1)) last_in_view = lab.world().tick();
        each_hit_of_first(lab, [&](const GameEvent&) {
            ++r.hits;
            r.worst_ms = grim::max(r.worst_ms, static_cast<f64>(lab.world().tick() - last_in_view) * kTickMs);
        });
    });
    return r;
}

struct PeekResult {
    u32 peeks = 0;
    f64 advantage_ms = 0.0;  // how much earlier the server has the shot of the one who peeks, on average
};

// Seat 0 steps out from behind the wall, seat 1 stands still and waits for them. Both cast 200 ms after the other
// appears on their screen.
PeekResult peek(f32 peeker_rtt, f32 holder_rtt) {
    constexpr f64 kReaction = 0.2;
    LatencyLab lab({Link{peeker_rtt}, Link{holder_rtt}}, build_corner_map);
    lab.place(0, Vec3(200, 100, 40));
    lab.place(1, Vec3(500, 150, 40));
    struct Side {
        f64 seen = -1.0;  // when the other appeared, -1: not in view
        bool cast = false;
        f64 landed = -1.0;  // when the server ran the cast
    } sides[2];
    bool going_out = true;
    for (u32 i = 0; i < 2; ++i) lab.give(i, "stormcaller_staff");
    lab.run(1.0);
    const auto drive = [&](u32 i, const NetClient& c, UserCmd& cmd) {
        Side& s = sides[i];
        const EntityState* es = shown_entity(c, lab.seat(1 - i).slot);
        const Vec3 corner = i == 0 ? Vec3(500, 150, 60) : Vec3(200, -100, 60);
        look_at(c, es ? box_center(shown_boxes(*es), kHitChest) : corner, cmd);
        if (es && s.seen < 0.0 && any_box_in_view(c.collision(), client_eye(c), shown_boxes(*es))) s.seen = lab.now();
        if (s.seen >= 0.0 && !s.cast && lab.now() >= s.seen + kReaction) {
            cmd.buttons = kButtonCast;
            s.cast = true;
        }
    };
    lab.seat(0).drive = [&](const NetClient& c, UserCmd& cmd) {
        drive(0, c, cmd);
        // Along the wall, wherever they look.
        const Vec3 origin = c.local_view().state.pm.origin;
        if (origin.y < -300.0f) going_out = false;
        const Vec3 way = grim::normalize(Vec3((200.0f - origin.x) * 0.01f, going_out ? -1.0f : 1.0f, 0.0f)) * 127.0f;
        const f32 yaw = grim::deg_to_rad(usercmd_angles(cmd).yaw);
        cmd.forward = static_cast<grim::i8>(way.x * std::cos(yaw) + way.y * std::sin(yaw));
        cmd.side = static_cast<grim::i8>(way.x * std::sin(yaw) - way.y * std::cos(yaw));
    };
    lab.seat(1).drive = [&](const NetClient& c, UserCmd& cmd) { drive(1, c, cmd); };
    PeekResult r;
    lab.run(40.0, [&] {
        for (u32 i = 0; i < 2; ++i) {
            refresh(lab, i);
            if (sides[i].cast && sides[i].landed < 0.0 && (lab.player(i).last_cmd.buttons & kButtonCast)) {
                sides[i].landed = lab.now();
            }
        }
        const f32 y = lab.player(0).pm.origin.y;
        if (!going_out && y > 250.0f) {
            // Well behind the wall for everybody: the next peek.
            if (sides[0].landed >= 0.0 && sides[1].landed >= 0.0) {
                ++r.peeks;
                r.advantage_ms += (sides[1].landed - sides[0].landed) * 1000.0;
            }
            sides[0] = sides[1] = Side{};
            going_out = true;
        }
    });
    if (r.peeks) r.advantage_ms /= static_cast<f64>(r.peeks);
    return r;
}

// What one player saw and heard of their own casts, and what the server made of them.
struct CastCount {
    u32 server[32] = {};  // events by kind
    u32 client[32] = {};
    NetClientStats stats;
};

// Works through everything `item` can do, for 20 s.
CastCount cast_all_ways(const char* item, const Link& link) {
    LatencyLab lab({link}, build_corner_map);
    lab.place(0, Vec3(-300, -500, 40));
    lab.give(0, item);
    lab.run(1.0);
    LatencyLab::Seat& seat = lab.seat(0);
    seat.client.reset_stats();
    u32 n = 0;
    seat.drive = [&](const NetClient&, UserCmd& cmd) {
        usercmd_set_angles(cmd, grim::Angles(-5.0f, static_cast<f32>(n % 360), 0.0f));
        const u32 phase = ++n % 200;
        if (n > 1200) return;  // all is over when the time is
        if (phase < 90) {
            if (phase % 30 < 20) cmd.buttons = kButtonCast;
        } else if (phase < 160) {
            if (phase % 50 < 30) cmd.buttons = kButtonAlt;
        } else if (phase == 180) {
            cmd.buttons = kButtonRecharge;
        }
    };
    CastCount r;
    const EntityHandle me = lab.world().player_handle(seat.slot);
    const auto count = [&](const GameEvent& e, u32* kinds) {
        if (e.type == GameEventType::Spell && e.entity.index() == me.index()) ++kinds[e.flags & kSpellEvKindMask];
    };
    lab.run(
        23.0,
        [&] {
            for (const GameEvent& e : lab.world().events()) count(e, r.server);
        },
        [&](u32) {
            for (const GameEvent& e : seat.client.events()) count(e, r.client);
        });
    r.stats = seat.client.stats();
    return r;
}

struct Flight {
    u32 casts = 0;
    u32 explosions = 0;
    u32 late = 0;          // clicks without a cast and its projectile in the same frame
    u32 most_at_once = 0;  // projectiles shown in one frame
    f32 most_jump = 0.0f;  // units a projectile moved in a frame beyond its speed
    f32 most_miss = 0.0f;  // units from where it was shown last to where it went off
};

// Casts a ball of fire at the wall 600 units away every two seconds.
Flight watch_projectiles(const Link& link) {
    LatencyLab lab({link}, build_corner_map);
    lab.place(0, Vec3(-300, 100, 40));
    lab.give(0, "fireball_staff");
    LatencyLab::Seat& seat = lab.seat(0);
    u32 n = 0;
    bool clicked = false;
    seat.drive = [&](const NetClient&, UserCmd& cmd) {
        if (++n % 128 != 0) return;
        cmd.buttons = kButtonCast;
        clicked = true;
    };
    Flight r;
    Vec3 last;
    bool flying = false;
    lab.run(
        20.0, [&] { refresh(lab, 0); },
        [&](u32) {
            const NetClient& c = seat.client;
            const EntityState* ball = nullptr;
            u32 shown = 0;
            for (u32 i = 0; i < c.entity_count(); ++i) {
                if (c.entity(i).type != static_cast<u8>(EntityType::Projectile)) continue;
                ball = &c.entity(i);
                ++shown;
            }
            r.most_at_once = grim::max(r.most_at_once, shown);
            const u32 casts = r.casts;
            for (const GameEvent& e : c.events()) {
                if (e.type != GameEventType::Spell) continue;
                const u32 kind = e.flags & kSpellEvKindMask;
                if (kind == kSpellEvCast) {
                    ++r.casts;
                    flying = false;
                } else if (kind == kSpellEvExplosion) {
                    ++r.explosions;
                    r.most_miss = grim::max(r.most_miss, grim::length(e.position - last));
                }
            }
            if (clicked && (r.casts == casts || !ball)) ++r.late;
            clicked = false;
            if (ball) {
                const f32 way = grim::length(ball->velocity) / static_cast<f32>(link.fps);
                if (flying) r.most_jump = grim::max(r.most_jump, grim::length(ball->origin - last) - way);
                last = ball->origin;
            }
            flying = ball != nullptr;
        });
    return r;
}

}  // namespace

TEST_CASE("latency: aiming at what the screen shows hits a moving head up to 150 ms and the body up to 200") {
    struct Row {
        Link link;
        u8 group;
        u32 percent;  // of the shots, at least
    };
    const Row rows[] = {
        {{0.0f}, kHitHead, 100},
        {{30.0f}, kHitHead, 100},
        {{60.0f}, kHitHead, 100},
        {{100.0f}, kHitHead, 100},
        {{150.0f}, kHitHead, 100},
        {{60.0f, 0.0f, 0.0f, 60.0}, kHitHead, 100},
        {{100.0f, 0.0f, 0.0f, 60.0}, kHitHead, 100},
        {{30.0f, 5.0f, 1.0f}, kHitHead, 100},
        {{60.0f, 15.0f, 2.0f}, kHitHead, 100},
        {{100.0f, 15.0f, 5.0f}, kHitHead, 95},
        // From here on the picture is older than sv_maxunlag: the shots fall a little behind a runner.
        {{150.0f, 0.0f, 0.0f, 60.0}, kHitChest, 100},
        {{150.0f, 15.0f, 5.0f}, kHitChest, 95},
        {{200.0f}, kHitChest, 100},
        {{200.0f, 5.0f, 1.0f}, kHitChest, 75},
    };
    for (const Row& row : rows) {
        CAPTURE(row.link.rtt_ms);
        CAPTURE(row.link.jitter_ms);
        CAPTURE(row.link.fps);
        const Aim r = shoot_strafing_player(row.link, row.group);
        CHECK(r.shots >= 20);
        CHECK(r.hits * 100 >= r.shots * row.percent);
    }
}

TEST_CASE("latency: who reached cover is hit for a tenth of a second at most, whatever the shooter's ping") {
    for (const f32 rtt : {0.0f, 30.0f, 60.0f, 100.0f, 150.0f, 200.0f, 300.0f}) {
        CAPTURE(rtt);
        const Retreat r = shoot_into_cover(Link{rtt});
        CHECK(r.shots >= 10);
        CHECK(r.worst_ms <= 100.0 + kTickMs);
        // A good connection keeps the shot it made in time.
        if (rtt <= 60.0f) CHECK(r.hits >= r.shots * 8 / 10);
    }
}

TEST_CASE("latency: a high ping does not help a peek") {
    const PeekResult even = peek(20.0f, 20.0f);
    CHECK(even.peeks >= 6);
    for (const f32 rtt : {60.0f, 100.0f, 150.0f, 200.0f}) {
        CAPTURE(rtt);
        const PeekResult r = peek(rtt, 20.0f);
        MESSAGE("peeker's advantage over a 20 ms player: ", r.advantage_ms, " ms with ", rtt, " ms, ",
                even.advantage_ms, " ms with 20 ms");
        CHECK(r.peeks >= 6);
        CHECK(r.advantage_ms <= even.advantage_ms + kTickMs);
    }
}

TEST_CASE("latency: own casts are seen and heard when they are made, once, and are the server's") {
    const char* const items[] = {"dagger",          "hex_wand",          "warden_wand",     "prism_wand",
                                 "thunder_rod",     "frostshard_staff",  "hellfire_censer", "gale_staff",
                                 "hunters_longbow", "fireball_staff",    "arcane_lancet",   "chain_lightning_tome",
                                 "void_lance",      "stormcaller_staff", "fog_scroll",      "sunburst_rune"};
    for (const char* item : items) {
        CAPTURE(std::string(item));
        u32 casts = 0;  // with the first of the connections
        for (const Link& link : {Link{0.0f}, Link{60.0f, 5.0f}, Link{200.0f, 5.0f}}) {
            CAPTURE(link.rtt_ms);
            const CastCount r = cast_all_ways(item, link);
            // A ping changes neither how often a player casts nor what a cast is.
            if (link.rtt_ms == 0.0f) casts = r.server[kSpellEvCast];
            CHECK(r.server[kSpellEvCast] == casts);
            CHECK(r.stats.cast_errors == 0);
            CHECK(r.stats.pred_errors == 0);
            CHECK(r.client[kSpellEvCast] + r.client[kSpellEvChannelStart] > 0);
            for (const u32 kind : {kSpellEvCast, kSpellEvTracer, kSpellEvDryFire, kSpellEvRechargeStart,
                                   kSpellEvRechargeDone, kSpellEvChannelStart, kSpellEvChannelStop}) {
                CAPTURE(kind);
                CHECK(r.client[kind] == r.server[kind]);
            }
            // The Ice Wall of the Frostshard Staff waits for the server: there may be no room for it.
            if (item != std::string_view("frostshard_staff")) CHECK(r.stats.casts_told == 0);
        }
    }
}

TEST_CASE("latency: a lost command corrects the cast that was shown") {
    const CastCount r = cast_all_ways("hex_wand", Link{200.0f, 15.0f, 5.0f});
    // Commands are sent three times; what is lost all the same comes right, and is not told twice.
    CHECK(r.stats.cast_checked > 1000);
    CHECK(r.stats.cast_errors <= 2);
    CHECK(r.client[kSpellEvCast] <= r.server[kSpellEvCast] + r.stats.cast_errors);
}

TEST_CASE("latency: an own projectile leaves the hand with the cast and goes off where it is seen") {
    for (const Link& link : {Link{0.0f}, Link{60.0f, 5.0f}, Link{200.0f, 5.0f}}) {
        CAPTURE(link.rtt_ms);
        const Flight r = watch_projectiles(link);
        CHECK(r.casts >= 9);
        CHECK(r.explosions >= r.casts - 1);
        CHECK(r.late == 0);
        CHECK(r.most_at_once == 1);
        CHECK(r.most_jump <= 2.0f);
        CHECK(r.most_miss <= 40.0f);  // a tick and a half of its flight
    }
}

TEST_CASE("latency: the server believes the view times of an honest client, also at 30 pictures a second") {
    for (const f64 fps : {30.0, 144.0}) {
        for (const Link& link :
             {Link{20.0f, 0.0f, 0.0f, fps}, Link{100.0f, 30.0f, 5.0f, fps}, Link{200.0f, 15.0f, 3.0f, fps}}) {
            CAPTURE(link.rtt_ms);
            CAPTURE(link.fps);
            LatencyLab lab({link}, build_corner_map);
            lab.run(20.0);
            NetServerClientInfo info;
            REQUIRE(lab.server().client_info(0, &info));
            CHECK(info.cmds_executed > 1200);
            CHECK(info.cmds_view_clamped * 100 <= info.cmds_executed);
        }
    }
}
