// A Warden under fire from several enemies (bots.md 5, headless matches 2026-12-19): the cover
// search (game/server/bot_cover.h), a holder under fire from two enemies falling back out of their
// sight while it keeps the site in view, a bot left with only its dagger closing in, and a bot
// shooting the enemy Skeletons it sees.
#include <doctest.h>

#include <cmath>
#include <memory>
#include <vector>

#include "bot_test_util.h"
#include "game/server/bot_cover.h"
#include "game/server/sv_minions.h"
#include "game/server/sv_spell.h"

using namespace game;
using btest::BotSim;

namespace {

// Each site has a Warden hold (a hint) 500 u west of its Nexus and, just beside it toward the
// room's middle line, a pillar (x 360..440, 340 u long): from the west the pillar hides a pocket
// east of it that still sees the site.
const Vec3 kHoldA(300.0f, 500.0f, 0.0f);
const Vec3 kPillarMin(360.0f, 560.0f, 0.0f);
const Vec3 kPillarMax(440.0f, 900.0f, 384.0f);
constexpr f32 kEye = 60.0f;

// `y` mirrored for site B (south of the room's middle line).
Vec3 at_site(char site, Vec3 a) { return site == 'A' ? a : Vec3(a.x, -a.y, a.z); }

std::vector<u8> pillar_map(bool pillars) {
    stest::MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 384));
    if (pillars) {
        b.world_box(kPillarMin, kPillarMax);
        b.world_box(Vec3(kPillarMin.x, -kPillarMax.y, 0), Vec3(kPillarMax.x, -kPillarMin.y, 384));
    }
    btest::add_sunder_entities(b);
    const auto kv = stest::MapBuilder::kv;
    for (const char site : {'A', 'B'}) {
        b.entity(kv("classname", "info_nav_hint") + kv("origin", stest::MapBuilder::vec(at_site(site, kHoldA))) +
                 kv("hint", "0") + kv("team", "2"));
    }
    return btest::with_navmesh(b.build(pillars ? "bots_cover_test" : "bots_open_test", 0xC0E7));
}

bool clear_line(const GameWorld& w, Vec3 from, Vec3 to) {
    return !w.collision().trace(from, to, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit();
}

// A Warden bot at its hold (hold_index 0 of its site) and Covenant humans that do not die.
struct Holder {
    std::vector<u8> map = pillar_map(true);
    std::unique_ptr<BotSim> sim;
    u32 bot = 0;
    char site = 'A';
    explicit Holder(u32 enemies) {
        sim = std::make_unique<BotSim>(btest::short_rules(), false, 7, false, &map);
        bot = static_cast<u32>(sim->add("holder", kTeamWardens));
        for (u32 i = 0; i < enemies; ++i) sim->w->add_player("enemy", kTeamCovenant, false);
        REQUIRE(sim->until(MatchPhase::Live, 64 * 10));
        site = sim->director.plan(kTeamWardens).hold_site[bot];
        REQUIRE((site == 'A' || site == 'B'));
        stest::place(*sim->w, bot, at_site(site, kHoldA) + Vec3(0, 0, 40));
        sim->w->player(bot)->health = 100000.0f;  // it lives through the crossfire, to show what it does
    }
    void place_enemy(u32 n, Vec3 at_a) {
        const u32 slot = bot + 1 + n;
        REQUIRE(stest::select_item(*sim->w, static_cast<i32>(slot), "hex_wand"));
        stest::place(*sim->w, slot, at_site(site, at_a) + Vec3(0, 0, 40));
        sim->w->player(slot)->health = 100000.0f;
    }
    // One tick: the enemies stand and aim at the holder, casting every other tick when `fire`.
    void step(u32 enemies, bool fire) {
        for (u32 n = 0; n < enemies; ++n) {
            const u32 slot = bot + 1 + n;
            const Vec3 d = sim->w->player(bot)->pm.origin - sim->w->player(slot)->pm.origin;
            game::UserCmd c = stest::cmd(std::atan2(d.y, d.x) * 180.0f / grim::kPi, 0.0f, 0, 0,
                                         fire && sim->w->tick() % 2 == 0 ? kButtonCast : 0);
            c.command_number = ++command_number;
            c.tick = sim->w->tick();
            sim->w->set_player_cmd(slot, c);
        }
        sim->step();
    }
    // Whether the holder stands out of every enemy's sight with the site in view.
    bool hidden(u32 enemies) const {
        const GameWorld& w = *sim->w;
        const Vec3 eye = bot_eye(*w.player(bot));
        bool out = clear_line(w, eye, sim->director.annotations().site(site)->center + Vec3(0, 0, kEye));
        for (u32 n = 0; n < enemies && out; ++n) out = !clear_line(w, bot_eye(*w.player(bot + 1 + n)), eye);
        return out;
    }
    u32 command_number = 0;
};

}  // namespace

TEST_CASE("bot cover: out of every enemy's sight, the site in view, away from them; none in the open") {
    const std::vector<u8> map = pillar_map(true);
    BotSim sim(btest::short_rules(), false, 7, false, &map);
    const GameWorld& w = *sim.w;
    const Vec3 lift(0.0f, 0.0f, kEye);
    const Vec3 threats[2] = {Vec3(-300.0f, 600.0f, 0.0f) + lift, Vec3(-300.0f, 350.0f, 0.0f) + lift};
    const Vec3 site = sim.director.annotations().site('A')->center;
    Vec3 cover;
    REQUIRE(bot_find_cover(w, kHoldA, threats, 2, site, &cover));
    // A place to stand (the bake leaves polygons inside the pillar: a trace from inside a solid
    // would see nothing and be seen by nobody), reachable from the hold.
    CHECK((w.collision().point_contents(cover + lift) & grim::gbsp::kMaskPlayerSolid) == 0);
    CHECK(w.nav().path_length(kHoldA, cover) > 0.0f);
    for (const Vec3& t : threats) {
        CHECK_FALSE(clear_line(w, t, cover + lift));
        CHECK(grim::length2d(cover - t) >= grim::length2d(kHoldA - t));
    }
    CHECK(clear_line(w, cover + lift, site + lift));
    CHECK(grim::length2d(cover - kHoldA) <= kCoverRange);
    // Nothing hides from enemies on two sides in an open room.
    const std::vector<u8> open = pillar_map(false);
    BotSim none(btest::short_rules(), false, 7, false, &open);
    CHECK_FALSE(bot_find_cover(*none.w, kHoldA, threats, 2, site, &cover));
}

// Headless matches: holders died to a second attacker while they fought the first (two or more
// enemies saw 67% of the Wardens killed on their hold).
TEST_CASE("bot cover: a holder under fire from two enemies falls back out of their sight, keeping the site in view") {
    Holder h(2);
    h.place_enemy(0, Vec3(-300.0f, 600.0f, 0.0f));
    h.place_enemy(1, Vec3(-300.0f, 350.0f, 0.0f));
    bool hidden = false;
    for (u32 t = 0; t < 64 * 3 && !hidden; ++t) {
        h.step(2, true);
        hidden = h.hidden(2);
    }
    CHECK(hidden);
    CHECK(h.sim->director.bot(h.bot).goal() == BotGoal::Hold);
    CHECK(h.sim->w->player(h.bot)->alive);
}

// Two enemies in sight that do not fire are no crossfire: the holder fights from its post.
TEST_CASE("bot cover: a holder that is not under fire holds its post") {
    Holder h(2);
    h.place_enemy(0, Vec3(-300.0f, 600.0f, 0.0f));
    h.place_enemy(1, Vec3(-300.0f, 350.0f, 0.0f));
    bool hidden = false;
    for (u32 t = 0; t < 64 * 3 && !hidden; ++t) {
        h.step(2, false);
        hidden = h.hidden(2);
    }
    CHECK(h.sim->director.sight(h.bot).visible[h.bot + 1]);
    CHECK_FALSE(hidden);
}

// Headless match (seed 1023): two Wardens with only their daggers left and the Covenant carrier stood
// 130 u apart, all in sight of each other, until the round ran out.
TEST_CASE("bot fight: a bot with only a melee item left closes in on its target") {
    Holder h(1);
    GameWorld& w = *h.sim->w;
    PlayerComponent* p = w.player(h.bot);
    for (u32 i = 0; i < p->inventory_count; ++i) {
        if (w.items().at(p->inventory[i]).slot == ItemSlot::Melee) continue;
        p->spell.charges[i] = 0;
        p->spell.reserve[i] = 0;
    }
    h.place_enemy(0, Vec3(50.0f, 500.0f, 0.0f));  // 250 u west of the hold, in the holder's view
    const PlayerComponent* q = w.player(h.bot + 1);
    const f32 health = q->health;
    f32 nearest = grim::length2d(q->pm.origin - p->pm.origin);
    for (u32 t = 0; t < 64 * 4 && q->health == health; ++t) {
        h.sim->step();
        nearest = grim::min(nearest, grim::length2d(q->pm.origin - w.player(h.bot)->pm.origin));
    }
    CHECK(nearest < 80.0f);
    CHECK(q->health < health);  // it hit
}

// Headless matches (seeds 1002 and 1054): a Warden stood 10 s behind a Covenant Skeleton that guarded
// the only doorway on its way; bots shot only players.
TEST_CASE("bot fight: with no enemy player in sight a bot shoots the enemy Skeletons it sees") {
    Holder h(1);
    GameWorld& w = *h.sim->w;
    const u32 enemy = h.bot + 1;
    stest::place(w, enemy, Vec3(1800.0f, 900.0f, 40.0f));  // behind the holder, out of its view
    const ItemSpellDef* bell = sv_spell_world(w)->spells.item(static_cast<u32>(h.sim->items.find_id("grave_bell")));
    REQUIRE(bell);
    const u16 item = static_cast<u16>(h.sim->items.find_id("grave_bell") + 1);
    REQUIRE(sv_minions_summon(w, w.player_handle(enemy), item, bell->cast[0].thrown.summon,
                              at_site(h.site, Vec3(-250.0f, 500.0f, 0.0f)), Vec3(1, 0, 0)) == 2);
    const auto alive = [&]() {
        u32 n = 0;
        for (u32 i = 0; i < w.entities().high_water(); ++i) {
            const MinionComponent* m = w.minions().get(i);
            n += m && !m->dead ? 1u : 0u;
        }
        return n;
    };
    for (u32 t = 0; t < 8; ++t) h.step(1, false);  // the sight (every 6 ticks) sees where it stands now
    REQUIRE_FALSE(h.sim->director.sight(h.bot).visible[enemy]);
    for (u32 t = 0; t < 64 * 10 && alive() > 0; ++t) h.step(1, false);
    CHECK(h.sim->director.bot(h.bot).stats().casts > 0);
    CHECK(alive() == 0);
}
